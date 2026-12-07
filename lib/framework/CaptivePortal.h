#ifndef CaptivePortal_h
#define CaptivePortal_h

// Makes a phone or PC that joins the board's hotspot pop up the board's own page by itself
// (Rhyno and Tikas, 7 Dec 2026: the phone joined Weighsoft-Esp-Reader and then did nothing).
//
// Phones and PCs check a fixed web address after joining a Wi-Fi to see if the internet is
// there (Android /generate_204, Apple /hotspot-detect.html, Windows /connecttest.txt, Firefox
// /success.txt ...). The hotspot's DNS answers every name with the board (APSettingsService),
// so those checks land here. Each is answered with a redirect to the board's address, which
// the phone takes as "sign in to this network" and opens. A page asked for under another name
// through the hotspot is sent to the address too, so the page always runs at 192.168.4.1.
// Nothing changes for a browser on the board's Wi-Fi address.

#include <Arduino.h>
#ifdef ESP32
#include <WiFi.h>
#include <AsyncTCP.h>
#elif defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESPAsyncTCP.h>
#endif
#include <ESPAsyncWebServer.h>

namespace CaptivePortal {

// Where a phone on the hotspot lands: the board's "Pick your Wi-Fi" list (Rhyno, 7 Dec 2026:
// joining the hotspot is for putting the scale on Wi-Fi). After the login the page goes on to it.
// It lists the networks; one tap gives the password box, the board's name and a static IP choice.
// Elsewhere: the board's home page, at the address the request came in on.
inline String homeUrl(AsyncWebServerRequest* request) {
  IPAddress local = request->client()->localIP();
  return String("http://") + local.toString() + (local == WiFi.softAPIP() ? "/wifi/scan" : "/");
}

// True for a request through the hotspot for a name that is not the board's address.
inline bool isForeignHost(AsyncWebServerRequest* request) {
  IPAddress local = request->client()->localIP();
  if (local != WiFi.softAPIP()) return false;
  String host = request->host();
  if (host.length() == 0) return false;
  int colon = host.indexOf(':');
  if (colon >= 0) host = host.substring(0, colon);
  return host != local.toString();
}

inline void redirect(AsyncWebServerRequest* request) {
  AsyncWebServerResponse* response = request->beginResponse(302, "text/plain", "");
  response->addHeader("Location", homeUrl(request));
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

// The checks phones and PCs make after joining a Wi-Fi.
inline void begin(AsyncWebServer* server) {
  static const char* const CHECKS[] = {
      "/generate_204",               // Android
      "/gen_204",                    // Android
      "/hotspot-detect.html",        // iPhone, iPad, Mac
      "/library/test/success.html",  // older Apple
      "/connecttest.txt",            // Windows 10/11
      "/ncsi.txt",                   // older Windows
      "/redirect",                   // Windows, after its check failed
      "/fwlink",                     // Windows
      "/canonical.html",             // Firefox, Ubuntu
      "/success.txt",                // Firefox
  };
  for (const char* path : CHECKS) {
    server->on(path, HTTP_GET, [](AsyncWebServerRequest* request) { redirect(request); });
  }
}

}  // namespace CaptivePortal

#endif
