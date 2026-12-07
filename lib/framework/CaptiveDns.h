#ifndef CaptiveDns_h
#define CaptiveDns_h

// The hotspot's DNS: every name a phone on the hotspot looks up is the board, so its
// "is there internet?" check reaches CaptivePortal.h and the sign-in page pops up.
// Answers come from captiveDnsReply() (host-tested). Only phones on the hotspot get an
// answer: a question from the board's Wi-Fi side is left alone.

#include <Arduino.h>
#include <IPAddress.h>
#include <WiFiUdp.h>
#include <CaptiveDnsReply.h>

class CaptiveDns {
 public:
  void begin(const IPAddress& ip, const IPAddress& mask) {
    _ip = ip;
    _mask = mask;
    _running = _udp.begin(53) == 1;
  }
  void stop() {
    if (_running) _udp.stop();
    _running = false;
  }
  // A few questions per call, so a burst never holds up the main loop.
  void loop() {
    if (!_running) return;
    for (int n = 0; n < 4; n++) {
      int size = _udp.parsePacket();
      if (size <= 0) return;
      IPAddress from = _udp.remoteIP();
      uint16_t port = _udp.remotePort();
      int got = _udp.read(_in, sizeof _in);
      if (got <= 0) continue;
      if (!onHotspot(from)) continue;
      uint8_t ip[4] = {_ip[0], _ip[1], _ip[2], _ip[3]};
      size_t reply = captiveDnsReply(_in, (size_t)got, ip, _out, sizeof _out);
      if (reply == 0) continue;
      _udp.beginPacket(from, port);
      _udp.write(_out, reply);
      _udp.endPacket();
    }
  }

 private:
  bool onHotspot(const IPAddress& from) const {
    for (int i = 0; i < 4; i++) {
      if ((from[i] & _mask[i]) != (_ip[i] & _mask[i])) return false;
    }
    return true;
  }

  WiFiUDP _udp;
  IPAddress _ip, _mask;
  bool _running = false;
  uint8_t _in[512];
  uint8_t _out[512];
};

#endif
