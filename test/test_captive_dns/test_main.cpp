// Host tests for the hotspot's DNS answer (lib/framework/CaptiveDnsReply.h).
// Run: pio test -e native -f test_captive_dns
//
// 7 Dec 2026: on Rhyno's Android the sign-in page never popped up. The laptop asked the board
// the same questions: a plain A question got 192.168.4.1, but one with Android's EDNS0 record got
// a 12-byte "no such name" (hex 123481030000000000000001), and AAAA got an A record. These cases
// pin the fix.

#include <string.h>
#include <unity.h>

#include "../../lib/framework/CaptiveDnsReply.h"

void setUp() {}
void tearDown() {}

static const uint8_t IP[4] = {192, 168, 4, 1};

// A question for connectivitycheck.gstatic.com of the given type; with_opt adds Android's EDNS0
// OPT record (ARCOUNT 1). Returns its length.
static size_t question(uint8_t *q, uint16_t type, bool with_opt) {
  const uint8_t head[12] = {0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, (uint8_t)(with_opt ? 1 : 0)};
  const uint8_t name[] = {17, 'c', 'o', 'n', 'n', 'e', 'c', 't', 'i', 'v', 'i', 't', 'y', 'c', 'h', 'e', 'c', 'k',
                          7,  'g', 's', 't', 'a', 't', 'i', 'c', 3, 'c', 'o', 'm', 0};
  size_t n = 0;
  memcpy(q + n, head, sizeof head);
  n += sizeof head;
  memcpy(q + n, name, sizeof name);
  n += sizeof name;
  q[n++] = (uint8_t)(type >> 8);
  q[n++] = (uint8_t)type;
  q[n++] = 0;
  q[n++] = 1;  // class IN
  if (with_opt) {
    const uint8_t opt[11] = {0, 0, 41, 0x04, 0xD0, 0, 0, 0x80, 0, 0, 0};  // root, OPT, 1232 bytes, DO
    memcpy(q + n, opt, sizeof opt);
    n += sizeof opt;
  }
  return n;
}

static void check_a_answer(const uint8_t *r, size_t n, size_t qlen_no_opt) {
  TEST_ASSERT_EQUAL(qlen_no_opt + 16, n);
  TEST_ASSERT_EQUAL_HEX8(0x12, r[0]);
  TEST_ASSERT_EQUAL_HEX8(0x34, r[1]);
  TEST_ASSERT_TRUE((r[2] & 0x80) != 0);        // a response
  TEST_ASSERT_EQUAL(0, r[3] & 0x0F);             // no error
  TEST_ASSERT_EQUAL(1, (r[4] << 8) | r[5]);      // one question
  TEST_ASSERT_EQUAL(1, (r[6] << 8) | r[7]);      // one answer
  TEST_ASSERT_EQUAL(0, (r[10] << 8) | r[11]);    // no extra records claimed
  const uint8_t *a = r + qlen_no_opt;
  TEST_ASSERT_EQUAL_HEX8(0xC0, a[0]);
  TEST_ASSERT_EQUAL_HEX8(0x0C, a[1]);
  TEST_ASSERT_EQUAL(1, (a[2] << 8) | a[3]);      // type A
  TEST_ASSERT_EQUAL(4, (a[10] << 8) | a[11]);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(IP, a + 12, 4);
}

void test_a_question_gets_the_board() {
  uint8_t q[128], r[256];
  size_t n = question(q, 1, false);
  check_a_answer(r, captiveDnsReply(q, n, IP, r, sizeof r), n);
}

void test_android_edns_question_gets_the_board_too() {
  uint8_t q[128], r[256];
  size_t plain = question(q, 1, false);
  size_t n = question(q, 1, true);
  check_a_answer(r, captiveDnsReply(q, n, IP, r, sizeof r), plain);
}

void test_ipv6_question_gets_no_error_and_no_answer() {
  uint8_t q[128], r[256];
  size_t plain = question(q, 28, false);
  size_t n = question(q, 28, true);
  size_t got = captiveDnsReply(q, n, IP, r, sizeof r);
  TEST_ASSERT_EQUAL(plain, got);
  TEST_ASSERT_EQUAL(0, r[3] & 0x0F);
  TEST_ASSERT_EQUAL(0, (r[6] << 8) | r[7]);
  TEST_ASSERT_EQUAL(0, (r[10] << 8) | r[11]);
  // HTTPS records (type 65, newer Android and Chrome): the same.
  n = question(q, 65, true);
  got = captiveDnsReply(q, n, IP, r, sizeof r);
  TEST_ASSERT_EQUAL(plain, got);
  TEST_ASSERT_EQUAL(0, (r[6] << 8) | r[7]);
}

void test_broken_or_odd_packets_get_nothing() {
  uint8_t q[128], r[256];
  size_t n = question(q, 1, false);
  TEST_ASSERT_EQUAL(0, captiveDnsReply(q, 11, IP, r, sizeof r));     // shorter than a header
  TEST_ASSERT_EQUAL(0, captiveDnsReply(q, n - 3, IP, r, sizeof r));  // cut in the type and class
  uint8_t reply[128];
  memcpy(reply, q, n);
  reply[2] |= 0x80;  // already a response
  TEST_ASSERT_EQUAL(0, captiveDnsReply(reply, n, IP, r, sizeof r));
  memcpy(reply, q, n);
  reply[5] = 2;  // two questions
  TEST_ASSERT_EQUAL(0, captiveDnsReply(reply, n, IP, r, sizeof r));
  memcpy(reply, q, n);
  reply[12] = 0xC0;  // a pointer where a label should be
  TEST_ASSERT_EQUAL(0, captiveDnsReply(reply, n, IP, r, sizeof r));
  TEST_ASSERT_EQUAL(0, captiveDnsReply(q, n, IP, r, 20));  // no room for the answer
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_a_question_gets_the_board);
  RUN_TEST(test_android_edns_question_gets_the_board_too);
  RUN_TEST(test_ipv6_question_gets_no_error_and_no_answer);
  RUN_TEST(test_broken_or_odd_packets_get_nothing);
  return UNITY_END();
}
