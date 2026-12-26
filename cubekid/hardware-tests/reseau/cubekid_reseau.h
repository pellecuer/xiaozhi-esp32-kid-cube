// CubeKid network for the test sketches, so the box can be moved without being flashed again.
//
// - The box remembers several Wi-Fi networks (home, grandma's, holidays) in flash, shared by every
//   sketch, and joins the strongest one it can hear.
// - With none around, it opens its own Wi-Fi "CubeKid" (password on its screen) and shows a QR code:
//   the parent scans it with a phone, picks the place's Wi-Fi in a list and types its password.
// - On the home network it gets the parent's list from the parent app (GET /box/wifi).
// - It finds the home PC (or Raspberry Pi) by itself: the last address that worked, then the one of
//   config_local.h if any, then every address of the local network, asking GET /health for
//   {"service":"cubekid"}. The search runs in its own task and never holds the screen.
//
// Edit this file in cubekid/hardware-tests/reseau/ only, then run copier.py there: the sketches keep a
// copy because Arduino only compiles the files of the sketch folder.

#pragma once

#include <DNSServer.h>
#include <HTTPClient.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>

#if __has_include("config_local.h")
#include "config_local.h"  // optional now: a first Wi-Fi and a first PC address
#endif

// Each file that includes this header gets its own copy (anonymous namespace): the game box builds
// the call cards and the family messages together.
namespace reseau {
namespace {

constexpr int kMaxNetworks = 8;
constexpr uint16_t kPort = 8090;
constexpr uint32_t kJoinMs = 12000;  // time given to one network before the next one

enum class State { kJoining, kSetup, kSearching, kReady, kNoServer };

struct Network {
    String ssid, password;
};

Network known[kMaxNetworks];
int known_count = 0;
Preferences store;
State state = State::kJoining;
bool changed = true;
String server_ip;
volatile bool search_done = false;
volatile bool search_running = false;
String found_ip;  // written by the search task, read once search_done is set

// ---- Remembered networks ------------------------------------------------------------------------

void Save() {
    store.putUChar("n", known_count);
    for (int i = 0; i < known_count; ++i) {
        store.putString((String("s") + i).c_str(), known[i].ssid);
        store.putString((String("p") + i).c_str(), known[i].password);
    }
}

void Load() {
    known_count = store.getUChar("n", 0);
    if (known_count > kMaxNetworks) known_count = kMaxNetworks;
    for (int i = 0; i < known_count; ++i) {
        known[i].ssid = store.getString((String("s") + i).c_str(), "");
        known[i].password = store.getString((String("p") + i).c_str(), "");
    }
    server_ip = store.getString("ip", "");
}

// first: the network goes to the front (the one just typed); otherwise it keeps its place.
void Remember(const String& ssid, const String& password, bool first) {
    if (ssid.isEmpty()) return;
    int at = -1;
    for (int i = 0; i < known_count; ++i)
        if (known[i].ssid == ssid) at = i;
    if (at >= 0 && !first) {
        if (known[at].password == password) return;
        known[at].password = password;
    } else {
        if (at < 0) at = known_count < kMaxNetworks ? known_count++ : kMaxNetworks - 1;
        if (first) {
            for (int i = at; i > 0; --i) known[i] = known[i - 1];
            at = 0;
        }
        known[at] = {ssid, password};
    }
    Save();
}

// ---- Joining a network --------------------------------------------------------------------------

int order[kMaxNetworks];  // known networks heard by the last scan, strongest first
int order_count = 0, trying = -1;
uint32_t trying_since = 0;

void ScanKnown() {
    order_count = 0;
    int heard = WiFi.scanNetworks();
    for (int h = 0; h < heard; ++h) {  // the scan is sorted by strength
        for (int i = 0; i < known_count; ++i) {
            bool listed = false;
            for (int k = 0; k < order_count; ++k) listed |= order[k] == i;
            if (!listed && WiFi.SSID(h) == known[i].ssid) order[order_count++] = i;
        }
    }
    WiFi.scanDelete();
    trying = -1;
}

void TryNext();
void StartSetup();

void TryNext() {
    if (++trying >= order_count) {
        StartSetup();  // nothing known around: the parent sets it from a phone
        return;
    }
    const Network& n = known[order[trying]];
    Serial.printf("wifi: trying %s\n", n.ssid.c_str());
    WiFi.begin(n.ssid.c_str(), n.password.c_str());
    trying_since = millis();
}

// ---- The setup page on the box's own Wi-Fi ------------------------------------------------------

DNSServer dns;
WebServer web(80);
bool web_started = false;
String ap_password;
String heard_list;  // <option> lines of the networks heard
String setup_note;  // shown on the page after a wrong password
String typed_ssid, typed_password;
uint32_t typed_at = 0;
uint32_t setup_since = 0;

String ApPassword() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    uint32_t n = (uint32_t(mac[3]) << 16 | uint32_t(mac[4]) << 8 | mac[5]) % 100000000UL;
    char out[9];
    snprintf(out, sizeof(out), "%08lu", (unsigned long)n);
    return out;
}

String Escape(const String& s) {
    String out;
    for (char c : s) {
        if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '&') out += "&amp;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

void SendPage() {
    String page =
        "<!DOCTYPE html><html lang=fr><meta charset=utf-8><meta name=viewport content='width=device-width'>"
        "<title>CubeKid</title><style>body{font:18px sans-serif;margin:24px;max-width:420px}"
        "select,input,button{font-size:18px;width:100%;padding:10px;margin:6px 0 16px;box-sizing:border-box}"
        "button{background:#2e8b57;color:#fff;border:0;border-radius:8px}.n{color:#b04020}</style>"
        "<h1>Wi-Fi de la bo\u00eete</h1>";
    if (setup_note.length()) page += "<p class=n>" + Escape(setup_note) + "</p>";
    page += "<form method=post action=/save><label>Wi-Fi du lieu (son nom est souvent sous la box internet)</label><select name=ssid>"
            "<option value=''>Choisis dans la liste</option>" + heard_list +
            "</select><label>Ou son nom, s'il n'est pas dans la liste</label><input name=other maxlength=32>"
            "<label>Mot de passe</label><input name=password type=password maxlength=63>"
            "<button>Connecter la bo\u00eete</button></form>"
            "<p>La bo\u00eete retient ce Wi-Fi : la prochaine fois ici, elle s'y connectera toute seule.</p>";
    web.send(200, "text/html; charset=utf-8", page);
}

void StartSetup() {
    Serial.println("wifi: no known network, setup page");
    int heard = WiFi.scanNetworks();
    heard_list = "";
    for (int h = 0; h < heard; ++h) {
        String s = Escape(WiFi.SSID(h));
        if (s.length() && heard_list.indexOf("value=\"" + s + "\"") < 0)
            heard_list += "<option value=\"" + s + "\">" + s + "</option>";
    }
    WiFi.scanDelete();
    // The box's own Wi-Fi only: a station still trying to join the old network hops from channel to
    // channel, and phones then fail to join "CubeKid".
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    ap_password = ApPassword();
    WiFi.softAP("CubeKid", ap_password.c_str());
    dns.start(53, "*", WiFi.softAPIP());  // every address leads to the page (phones open it by themselves)
    if (!web_started) {
        web.on("/", HTTP_GET, SendPage);
        web.on("/save", HTTP_POST, [] {
            typed_ssid = web.arg("other");
            typed_ssid.trim();
            if (typed_ssid.isEmpty()) typed_ssid = web.arg("ssid");
            typed_password = web.arg("password");
            web.send(200, "text/html; charset=utf-8",
                     "<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
                     "<p style='font:20px sans-serif;margin:24px'>Merci ! La bo\u00eete se connecte. "
                     "Si son \u00e9cran montre encore le QR code dans une minute, le mot de passe n'\u00e9tait "
                     "pas le bon : recommence.</p>");
            typed_at = millis();
        });
        web.onNotFound([] {
            web.sendHeader("Location", "http://192.168.4.1/", true);
            web.send(302, "text/plain", "");
        });
        web.begin();
        web_started = true;
    }
    state = State::kSetup;
    setup_since = millis();
    changed = true;
}

void StopSetup() {
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
}

// ---- Finding the home PC ------------------------------------------------------------------------

bool IsCubeKid(const String& ip, int timeout_ms) {
    HTTPClient http;
    http.setConnectTimeout(timeout_ms);
    http.setTimeout(2000);
    if (!http.begin("http://" + ip + ":" + kPort + "/health")) return false;
    bool ok = http.GET() == 200 && http.getString().indexOf("\"service\":\"cubekid\"") >= 0;
    http.end();
    return ok;
}

void SearchTask(void* hint_arg) {
    String* hint = static_cast<String*>(hint_arg);
    String found;
    if (hint->length() && IsCubeKid(*hint, 1500)) found = *hint;
#ifdef CUBEKID_SERVER_IP
    if (found.isEmpty() && IsCubeKid(CUBEKID_SERVER_IP, 1500)) found = CUBEKID_SERVER_IP;
#endif
    if (found.isEmpty()) {  // every address of the local network (a /24, like home routers give)
        IPAddress me = WiFi.localIP();
        for (int last = 1; last < 255 && found.isEmpty() && WiFi.status() == WL_CONNECTED; ++last) {
            if (last == me[3]) continue;
            IPAddress ip(me[0], me[1], me[2], last);
            WiFiClient probe;
            if (probe.connect(ip, kPort, 120)) {  // nothing listens there: skipped in a blink
                probe.stop();
                if (IsCubeKid(ip.toString(), 1000)) found = ip.toString();
            }
        }
    }
    delete hint;
    found_ip = found;
    search_done = true;
    search_running = false;
    vTaskDelete(nullptr);
}

void StartSearch() {
    if (search_running) return;
    search_running = true;
    search_done = false;
    state = State::kSearching;
    changed = true;
    xTaskCreate(SearchTask, "cubekid_search", 6144, new String(server_ip), 1, nullptr);
}

// The parent's networks from the parent app, kept for the next move.
void FetchParentNetworks() {
    HTTPClient http;
    http.setTimeout(3000);
    if (!http.begin("http://" + server_ip + ":" + kPort + "/box/wifi")) return;
    if (http.GET() == 200) {
        String lines = http.getString();
        int start = 0;
        while (start < (int)lines.length()) {
            int end = lines.indexOf('\n', start);
            if (end < 0) end = lines.length();
            int tab = lines.indexOf('\t', start);
            if (tab > start && tab < end) Remember(lines.substring(start, tab), lines.substring(tab + 1, end), false);
            start = end + 1;
        }
    }
    http.end();
}

// ---- What the sketches call ---------------------------------------------------------------------

void Begin() {
    store.begin("cubekid_net", false);
    Load();
#ifdef CUBEKID_WIFI_SSID
    Remember(CUBEKID_WIFI_SSID, CUBEKID_WIFI_PASSWORD, false);
#endif
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    ScanKnown();
    TryNext();
}

// Call it at every turn of loop().
void Loop() {
    uint32_t now = millis();
    switch (state) {
        case State::kSetup:
            dns.processNextRequest();
            web.handleClient();
            if (!typed_at && known_count && now - setup_since > 300000 && WiFi.softAPgetStationNum() == 0) {
                StopSetup();  // nobody on the setup page: maybe the router was only slow to start
                state = State::kJoining;
                changed = true;
                ScanKnown();
                TryNext();
                break;
            }
            if (typed_at && now - typed_at > 1500) {  // the phone got its answer: now join
                typed_at = 0;
                if (typed_ssid.isEmpty()) {  // the list was left on "Choisis dans la liste"
                    setup_note = "Choisis d'abord le Wi-Fi du lieu dans la liste.";
                    break;
                }
                StopSetup();
                WiFi.begin(typed_ssid.c_str(), typed_password.c_str());
                uint32_t t0 = millis();
                while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
                wl_status_t why = WiFi.status();
                if (WiFi.status() == WL_CONNECTED) {
                    Remember(typed_ssid, typed_password, true);
                    StartSearch();
                } else {
                    setup_note = "La bo\u00eete n'a pas pu rejoindre \u00ab " + typed_ssid + " \u00bb" +
                                           (why == WL_NO_SSID_AVAIL ? " : elle ne l'entend pas d'ici (trop loin, ou 5 GHz seulement ?)."
                                                                    : " : v\u00e9rifie le Wi-Fi choisi et son mot de passe.");
                    Serial.printf("wifi: join %s failed, status %d\n", typed_ssid.c_str(), int(why));
                    StartSetup();
                }
            }
            break;
        case State::kJoining:
            if (WiFi.status() == WL_CONNECTED) {
                StartSearch();
            } else if (now - trying_since > kJoinMs) {
                TryNext();
            }
            break;
        case State::kSearching:
            if (search_done) {
                search_done = false;
                server_ip = found_ip;
                if (server_ip.length()) {
                    store.putString("ip", server_ip);
                    FetchParentNetworks();
                    state = State::kReady;
                } else {
                    state = State::kNoServer;
                }
                changed = true;
            }
            break;
        case State::kReady:
        case State::kNoServer:
            if (WiFi.status() != WL_CONNECTED) {  // the Wi-Fi went away: auto reconnect, else start again
                static uint32_t lost_at = 0;
                if (!lost_at) lost_at = now;
                if (now - lost_at > 30000) {
                    lost_at = 0;
                    state = State::kJoining;
                    ScanKnown();
                    TryNext();
                    changed = true;
                }
            } else if (state == State::kNoServer) {
                static uint32_t retry_at = 0;
                if (now - retry_at > 60000) {  // the PC may have been switched on since
                    retry_at = now;
                    StartSearch();
                }
            }
            break;
    }
}

bool Ready() { return state == State::kReady && WiFi.status() == WL_CONNECTED; }

String Url(const String& path) { return "http://" + server_ip + ":" + kPort + path; }

// A request to the PC could not even connect: look for it again (it may have a new address).
void Lost() {
    if (state == State::kReady) StartSearch();
}

// True once after each change of state, to redraw the screen.
bool Changed() {
    bool c = changed;
    changed = false;
    return c;
}

bool InSetup() { return state == State::kSetup; }

// A short line for the bottom of the screen ("" when all is well).
const char* StatusText() {
    switch (state) {
        case State::kJoining: return "Wi-Fi en attente...";
        case State::kSearching: return "Je cherche l'ordinateur de la maison...";
        case State::kNoServer: return "Ordinateur introuvable : le service CubeKid tourne ?";
        case State::kSetup: return "R\xC3\xA9glage du Wi-Fi";
        default: return WiFi.status() == WL_CONNECTED ? "" : "Wi-Fi en attente...";
    }
}

// The setup screen: a QR code that joins the box's Wi-Fi, and the same in words.
template <class Canvas>
void DrawSetup(Canvas& c) {
    c.fillScreen(TFT_WHITE);
    String qr = "WIFI:T:WPA;S:CubeKid;P:" + ap_password + ";;";
    c.qrcode(qr.c_str(), 8, 28, 150, 4);
    c.setTextColor(TFT_BLACK);
    c.setFont(&fonts::efontJA_16_b);
    c.setTextDatum(top_left);
    c.drawString("Nouveau lieu ?", 168, 30);
    c.setFont(&fonts::efontJA_12);
    const char* lines[] = {"1. Scanne le QR code", "   avec ton t\xC3\xA9l\xC3\xA9phone.", "2. Choisis le Wi-Fi",
                           "   d'ici et son mot", "   de passe."};
    for (int i = 0; i < 5; ++i) c.drawString(lines[i], 168, 62 + i * 18);
    c.drawString(("Wi-Fi : CubeKid   mot de passe : " + ap_password).c_str(), 8, 196);
    c.drawString("Puis ouvre 192.168.4.1 si la page ne vient pas.", 8, 216);
}

}  // namespace
}  // namespace reseau
