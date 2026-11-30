/**
 * @file tests/unit/test_thread_safe.cpp
 * @brief Concurrent queue and event retirement contracts.
 */
#include <gtest/gtest.h>
#include <src/thread_safe.h>

#include <chrono>
#include <thread>
#include <stdexcept>

using namespace std::chrono_literals;

TEST(ThreadSafe, StopRejectsBufferedOutput) {
  safe::queue_t<int> queue;
  queue.raise(1);
  EXPECT_TRUE(queue.peek());
  queue.stop();
  queue.raise(2);
  EXPECT_FALSE(queue.running());
  EXPECT_FALSE(queue.peek());
  EXPECT_FALSE(queue.pop(0ms));
  EXPECT_FALSE(queue.pop());
}

TEST(ThreadSafe, TimedConsumerWakesOnStop) {
  safe::queue_t<int> queue;
  std::thread reader([&] { EXPECT_FALSE(queue.pop(5s)); });
  queue.stop();
  reader.join();
}

TEST(ThreadSafe, IndependentOutputRetirement) {
  safe::queue_t<int> native, alternative;
  std::thread writer([&] {
    for (int i = 0; i < 1000; ++i) {
      alternative.raise(i);
      (void) alternative.peek();
      (void) alternative.running();
    }
  });
  alternative.stop();
  writer.join();
  native.raise(42);
  EXPECT_EQ(native.pop(0ms), std::optional<int>(42));
  EXPECT_TRUE(native.running());
  EXPECT_FALSE(alternative.pop(0ms));
}

TEST(ThreadSafe, RetiredEventRejectsBufferedSignal) {
  safe::event_t<int> event;
  event.raise(1);
  event.stop();
  EXPECT_FALSE(event.running());
  EXPECT_FALSE(event.peek());
  EXPECT_FALSE(event.pop(0ms));
  EXPECT_FALSE(event.view(0ms));
  event.reset();
  event.raise(2);
  EXPECT_EQ(event.pop(0ms), std::optional<int>(2));
}

TEST(ThreadSafe, ExpiredPostsAreRecreated) {
  auto mailbox = std::make_shared<safe::mail_raw_t>();
  // Reproduce the interval before a retiring post acquires the cleanup lock.
  mailbox->id_to_post.emplace("queue", std::weak_ptr<void> {});
  mailbox->id_to_post.emplace("event", std::weak_ptr<void> {});
  auto queue = mailbox->queue<int>("queue");
  auto event = mailbox->event<int>("event");
  ASSERT_TRUE(queue);
  ASSERT_TRUE(event);
  queue->raise(1);
  event->raise(2);
  mailbox->cleanup();
  EXPECT_EQ(mailbox->queue<int>("queue"), queue);
  EXPECT_EQ(mailbox->event<int>("event"), event);
  EXPECT_EQ(queue->pop(0ms), std::optional<int>(1));
  EXPECT_EQ(event->pop(0ms), std::optional<int>(2));
}

TEST(ThreadSafe, SamePostNameInIndependentMailboxes) {
  auto first = std::make_shared<safe::mail_raw_t>();
  auto second = std::make_shared<safe::mail_raw_t>();
  auto native = first->queue<int>("packets");
  auto alternative = second->queue<int>("packets");
  EXPECT_NE(native, alternative);
  native->raise(1);
  alternative->raise(2);
  alternative->stop();
  EXPECT_FALSE(alternative->pop(0ms));
  EXPECT_EQ(native->pop(0ms), std::optional<int>(1));
  EXPECT_TRUE(native->running());
}

TEST(ThreadSafe, RegistrationQueueNeverDiscardsAcceptedWork) {
  safe::queue_t<int> queue {2};
  EXPECT_TRUE(queue.try_raise(1));
  EXPECT_TRUE(queue.try_raise(2));
  EXPECT_FALSE(queue.try_raise(3));
  EXPECT_EQ(queue.pop(0ms), std::optional<int>(1));
  EXPECT_TRUE(queue.try_raise(3));
  EXPECT_EQ(queue.pop(0ms), std::optional<int>(2));
  EXPECT_EQ(queue.pop(0ms), std::optional<int>(3));
  queue.stop();
  EXPECT_FALSE(queue.try_raise(4));
}

TEST(ThreadSafe, MediaQueueRetainsExistingOverflowPolicy) {
  safe::queue_t<int> queue {2};
  queue.raise(1);
  queue.raise(2);
  queue.raise(3);
  EXPECT_EQ(queue.pop(0ms), std::optional<int>(3));
  EXPECT_FALSE(queue.pop(0ms));
}

TEST(ThreadSafe, SharedContextFailedStartReleasesMembers) {
  struct alignas(64) Context {
    std::shared_ptr<int> resource;
  };
  auto resource = std::make_shared<int>(42);
  int starts = 0, stops = 0;
  auto shared = safe::make_shared<Context>([&](Context &ctx) {
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(&ctx) % alignof(Context), 0u);
    ctx.resource = resource;
    return ++starts == 1 ? -1 : 0;
  }, [&](Context &) { ++stops; });
  EXPECT_FALSE(shared.ref());
  EXPECT_EQ(resource.use_count(), 1);
  EXPECT_EQ(stops, 0);
  auto first = shared.ref();
  ASSERT_TRUE(first);
  EXPECT_EQ(resource.use_count(), 2);
  decltype(first) second;
  second = first;
  EXPECT_EQ(second.get(), first.get());
  first.release();
  first.release();
  EXPECT_EQ(stops, 0);
  EXPECT_EQ(*second->resource, 42);
  second.release();
  EXPECT_EQ(stops, 1);
  EXPECT_EQ(resource.use_count(), 1);
  EXPECT_EQ(starts, 2);
}

TEST(ThreadSafe, SharedContextAssignmentRetiresPreviousOwner) {
  int stops = 0;
  auto a = safe::make_shared<int>([](int &v) { v = 1; return 0; }, [&](int &) { ++stops; });
  auto b = safe::make_shared<int>([](int &v) { v = 2; return 0; }, [&](int &) { ++stops; });
  auto first = a.ref();
  auto second = b.ref();
  first = second;
  EXPECT_EQ(stops, 1);
  EXPECT_EQ(first.get(), second.get());
  first.release();
  second.release();
  EXPECT_EQ(stops, 2);
}

TEST(ThreadSafe, SharedContextExceptionReleasesMembers) {
  struct Context {
    std::shared_ptr<int> resource;
  };
  auto resource = std::make_shared<int>(42);
  int starts = 0, stops = 0;
  auto shared = safe::make_shared<Context>([&](Context &ctx) {
    ctx.resource = resource;
    if (++starts == 1) {
      throw std::runtime_error("test initialization failure");
    }
    return 0;
  }, [&](Context &) { ++stops; });
  bool threw = false;
  try {
    (void) shared.ref();
  } catch (const std::runtime_error &) {
    threw = true;
  }
  EXPECT_TRUE(threw);
  EXPECT_EQ(resource.use_count(), 1);
  EXPECT_EQ(stops, 0);
  auto next = shared.ref();
  ASSERT_TRUE(next);
  next.release();
  EXPECT_EQ(stops, 1);
  EXPECT_EQ(resource.use_count(), 1);
}
