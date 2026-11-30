/**
 * @file tests/unit/test_thread_safe.cpp
 * @brief Concurrent queue and event retirement contracts.
 */
#include <gtest/gtest.h>
#include <src/thread_safe.h>

#include <chrono>
#include <thread>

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
