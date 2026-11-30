/**
 * @file tests/unit/test_crypto.cpp
 * @brief Tests for the GameStream host certificate and its pairing signature.
 */
#include <gtest/gtest.h>

#include "src/crypto.h"

TEST(Crypto, CreatesMatchingSelfSignedHostCredentials) {
  constexpr auto common_name = "Sunshine Gamestream Host";
  const auto credentials = crypto::gen_creds(common_name, 2048);
  auto cert = crypto::x509(credentials.x509);
  auto key = crypto::pkey(credentials.pkey);
  ASSERT_TRUE(cert);
  ASSERT_TRUE(key);
  EXPECT_EQ(X509_check_private_key(cert.get(), key.get()), 1);
  EXPECT_EQ(X509_verify(cert.get(), key.get()), 1);
  util::safe_ptr<X509_NAME, X509_NAME_free> name {X509_NAME_new()};
  ASSERT_TRUE(name);
  ASSERT_EQ(X509_NAME_add_entry_by_txt(name.get(), "CN", MBSTRING_ASC,
                                     reinterpret_cast<const unsigned char *>(common_name), -1, -1, 0), 1);
  EXPECT_EQ(X509_NAME_cmp(X509_get_subject_name(cert.get()), name.get()), 0);
  EXPECT_EQ(X509_NAME_cmp(X509_get_issuer_name(cert.get()), name.get()), 0);
  EXPECT_EQ(crypto::signature(cert).size(), 256);
}
