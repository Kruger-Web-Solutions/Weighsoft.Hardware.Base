#ifndef CaptiveDnsReply_h
#define CaptiveDnsReply_h

// The answer the board's hotspot gives to a DNS question: every name is the board (the
// captive portal, CaptivePortal.h). Pure C++ with no Arduino, so the host tests check it
// (test/test_captive_dns).
//
// Why not the core's DNSServer (7 Dec 2026, Rhyno's Android test: no pop-up): it answers only
// a question with no extra records, and Android's resolver adds one (the EDNS0 "OPT" record),
// so every Android lookup got "no such name" and Android never reached the sign-in check. It
// also answered an IPv6 (AAAA) question with an IPv4 record. Here:
// - one question, whatever extra records come with it (they are not echoed back);
// - an A (or ANY) question in class IN gets the board's IPv4 address;
// - any other type (AAAA, HTTPS ...) gets "no error, no answer", so the phone falls back to A;
// - not a standard query, a reply, or a broken packet: no answer at all (0).

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static const uint32_t CAPTIVE_DNS_TTL = 10;  // seconds: short, so a phone forgets it soon after leaving

// Builds the reply to `query` in `out`. ip is the board's address, a.b.c.d as ip[0..3].
// Returns the reply's length, or 0 when there is nothing to send.
inline size_t captiveDnsReply(const uint8_t* query, size_t len, const uint8_t ip[4], uint8_t* out, size_t cap) {
  if (query == nullptr || out == nullptr || len < 12) return 0;
  const bool isQuery = (query[2] & 0x80) == 0;
  const uint8_t opcode = (query[2] >> 3) & 0x0F;
  const uint16_t questions = (uint16_t)((query[4] << 8) | query[5]);
  if (!isQuery || opcode != 0 || questions != 1) return 0;
  // The name: labels of at most 63, ending with a 0 length, no pointers in a question.
  size_t at = 12;
  while (true) {
    if (at >= len) return 0;
    const uint8_t label = query[at];
    if (label == 0) {
      at++;
      break;
    }
    if (label > 63) return 0;
    at += 1 + label;
    if (at - 12 > 255) return 0;
  }
  if (at + 4 > len) return 0;
  const uint16_t qtype = (uint16_t)((query[at] << 8) | query[at + 1]);
  const uint16_t qclass = (uint16_t)((query[at + 2] << 8) | query[at + 3]);
  const size_t questionEnd = at + 4;
  const bool answer = (qtype == 1 || qtype == 255) && qclass == 1;
  const size_t total = questionEnd + (answer ? 16 : 0);
  if (total > cap) return 0;

  memcpy(out, query, questionEnd);
  out[2] = (uint8_t)(0x80 | (query[2] & 0x79) | 0x04);  // response, same opcode, authoritative, same RD
  out[3] = 0x80;                                          // recursion available, no error
  out[4] = 0;
  out[5] = 1;                       // one question
  out[6] = 0;
  out[7] = answer ? 1 : 0;          // answers
  out[8] = out[9] = out[10] = out[11] = 0;  // no authority, no extra records
  if (answer) {
    uint8_t* a = out + questionEnd;
    a[0] = 0xC0;
    a[1] = 0x0C;  // the name: a pointer to the question's
    a[2] = 0;
    a[3] = 1;  // type A
    a[4] = 0;
    a[5] = 1;  // class IN
    a[6] = (uint8_t)(CAPTIVE_DNS_TTL >> 24);
    a[7] = (uint8_t)(CAPTIVE_DNS_TTL >> 16);
    a[8] = (uint8_t)(CAPTIVE_DNS_TTL >> 8);
    a[9] = (uint8_t)CAPTIVE_DNS_TTL;
    a[10] = 0;
    a[11] = 4;
    memcpy(a + 12, ip, 4);
  }
  return total;
}

#endif
