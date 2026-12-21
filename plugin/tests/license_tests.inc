// Lizenzmodul (Block 12, M1–M3): PT1–PT7 aus LIZENZSERVER-M0-M1.md 4.8, PT8–PT11 aus LIZENZSERVER-M2.md 4.6,
// PT12–PT15 aus LIZENZSERVER-M3.md 4.3.
// Wird in unit_tests.cpp eingebunden (wie biz_tests.inc). Die Testvektoren erzeugt Lizenzserver 2
// (tests/Feature/FileMaker/FileMakerTestVectorsTest.php, tools/filemaker-testvektoren.sh); sie tragen das Ergebnis
// der Referenzauswertung. Jede Abweichung zwischen Plugin und Server fällt hier auf.

namespace licensetest {

namespace lic = gfm::license;
using JV = gfm::json::Value;

// Objekte rekursiv nach Schlüssel sortieren; bei doppelten Schlüsseln gilt der letzte (wie PHP)
JV canonical(const JV& v) {
    JV out = v;
    if (v.is(JV::Type::Array)) {
        for (auto& i : out.items) i = canonical(i);
    } else if (v.is(JV::Type::Object)) {
        std::map<std::string, JV> sorted;
        for (const auto& m : v.members) sorted[m.first] = canonical(m.second);
        out.members.clear();
        for (auto& m : sorted) out.members.emplace_back(m.first, m.second);
    }
    return out;
}
std::string canon(const JV& v) { return gfm::json::serialize(canonical(v)); }

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string vectors_path() {
    if (const char* p = std::getenv("GFM_LICENSE_VECTORS")) return p;
    return (std::filesystem::path(__FILE__).parent_path() / "license" / "vectors.json").string();
}

const char* kPkcs1 =
    "-----BEGIN RSA PUBLIC KEY-----\n"
    "MIIBigKCAYEArh8iKA7lSGmwCo5IUfgFaml0ld4Lc8j24TLijSb1vFY4hLVOTYQJ\n"
    "Xv54QiJyo3XPYc7xvRh3ezHVgNfMtA5DeZDt0LWRRATnviR9hrNqJOklq0eWuYbF\n"
    "O1kFhqZWjsaUK5mNFo5MCfY3n0R0LPqp7VQ971atKCe5SESFlQas1fLKbj7cKxvy\n"
    "IkL5vKXZzwni6SEseU0gN4XZhtix2G2M7knR5YCjfoZFgooKo0p5xRseux7HPi6o\n"
    "XAqm51WVeJ7RfaHsrLcptl2f5lCmz2IxDi4JCfeYKrlkMW+4EVMYUWTgyQOUPzT5\n"
    "4Nxf4v7injgaZFrLj9lVFMmqKfA21/1skOnke/CIWaAYRxEJe1Eq8rGBSe30WpbB\n"
    "bIU0W3yvIjr1uQRKin6uyDh9dR5bJFgnAMAT3gvLArNsE8Q4araARk0pJSanIYs3\n"
    "UhpW2F3dZBmga7DiB+zLkY0XfFmcXdR4v59GivMezimk38LfHlXfbWZ5Wv65rrRv\n"
    "vnKzPPz0eNzrAgMBAAE=\n"
    "-----END RSA PUBLIC KEY-----\n";

lic::KeySet keys_of(const JV& keys) {
    lic::KeySet ks;
    for (const auto& m : keys.members) ks.add(m.first, m.second.s);
    return ks;
}

// PT1: base64url und JWS-Zerlegung
void test_base64url() {
    std::string out;
    CHECK(lic::base64url_decode_strict("QQ", out) && out == "A");
    CHECK(lic::base64url_decode_strict("QUI", out) && out == "AB");
    CHECK(lic::base64url_decode_strict("QUJD", out) && out == "ABC");
    CHECK(lic::base64url_decode_strict("-_8", out) && out == std::string("\xfb\xff", 2));
    CHECK(!lic::base64url_decode_strict("", out));
    CHECK(!lic::base64url_decode_strict("QQ==", out));  // Padding ist in JWS verboten
    CHECK(!lic::base64url_decode_strict("Q", out));     // Länge mod 4 = 1
    CHECK(!lic::base64url_decode_strict("QU+D", out));  // Standard-Alphabet
    CHECK(!lic::base64url_decode_strict("QU/D", out));
    CHECK(!lic::base64url_decode_strict("QU D", out));
    CHECK(!lic::base64url_decode_strict("QUJD\n", out));
    for (int len = 0; len < 70; ++len) {
        const std::string raw = lic::random_bytes(static_cast<size_t>(len));
        const std::string enc = lic::base64url_encode(raw);
        CHECK(enc.find_first_of("+/=") == std::string::npos);
        if (len > 0) CHECK(lic::base64url_decode_strict(enc, out) && out == raw);
    }
    CHECK_EQ(lic::random_bytes(32).size(), size_t(32));
    CHECK(lic::random_bytes(16) != lic::random_bytes(16));
    // Zeitformat der Nachweise
    long long t = 0;
    JV s;
    s.type = JV::Type::String;
    s.s = "2026-01-10T12:00:00Z";
    CHECK(lic::parse_utc(&s, t) && t == 1768046400);
    CHECK_EQ(lic::format_utc(1768046400), std::string("2026-01-10T12:00:00Z"));
    s.s = "2028-02-29T23:59:59Z";
    CHECK(lic::parse_utc(&s, t) && lic::format_utc(t) == s.s);
    for (const char* bad : {"2026-02-29T00:00:00Z", "2026-13-01T00:00:00Z", "2026-01-10T24:00:00Z", "2026-01-10T12:00:00+00:00",
                            "2026-01-10 12:00:00Z", "2026-01-10T12:00:00.000Z", ""}) {
        s.s = bad;
        CHECK(!lic::parse_utc(&s, t));
    }
    CHECK_EQ(lic::format_utc(0), std::string("1970-01-01T00:00:00Z"));
    CHECK_EQ(lic::format_utc(-1), std::string("1969-12-31T23:59:59Z"));
    // SHA-256 aus Mbed TLS = SHA-256 aus util
    gfm::Sha256 h;
    h.update("gfm", 3);
    std::string hex;
    for (unsigned char c : lic::sha256("gfm")) {
        static const char* d = "0123456789abcdef";
        hex += d[c >> 4];
        hex += d[c & 15];
    }
    CHECK_EQ(hex, h.hex_digest());
}

// PT2/PT3: Schlüssel und Einzelprüfung eines Nachweises
void test_keys_and_proofs(const JV& doc) {
    const std::string spki = doc.get("keys")->get("test-fm-1")->s;
    {
        lic::KeySet ks;
        ks.add("test-fm-1", spki);
        CHECK(ks.has("test-fm-1") && ks.size() == 1);
        CHECK(throws_code([&] { ks.add("test-fm-1", spki); }, "LICENSE_CONFIG_INVALID"));  // doppelt
        CHECK(throws_code([&] { ks.add("a b", spki); }, "LICENSE_CONFIG_INVALID"));        // kid ungültig
        CHECK(throws_code([&] { ks.add("", spki); }, "LICENSE_CONFIG_INVALID"));
        CHECK(throws_code([&] { ks.add("x", "kein PEM"); }, "LICENSE_CONFIG_INVALID"));
        CHECK(throws_code([&] { ks.add("y", "-----BEGIN PRIVATE KEY-----\nMII=\n-----END PRIVATE KEY-----\n"); },
                          "LICENSE_CONFIG_INVALID"));
        ks.add("test-pkcs1", kPkcs1);  // PKCS#1 („BEGIN RSA PUBLIC KEY“) wie bei CryptVerifySignature
        std::string cr = spki;
        std::replace(cr.begin(), cr.end(), '\n', '\r');  // Zeilenenden aus FileMaker
        ks.add("test-cr", cr);
        CHECK_EQ(ks.size(), size_t(3));
    }
    // Erster gültiger Fall: Lease einzeln prüfen
    const JV* first = nullptr;
    for (const auto& c : doc.get("cases")->items)
        if (c.get("name")->s == "kauf/gueltig") first = &c;
    CHECK(first != nullptr);
    if (!first) return;
    const lic::KeySet ks = keys_of(*doc.get("keys"));
    const std::string lease = first->get("store")->get("proofs")->get("lease")->s;
    const std::string grant = first->get("store")->get("proofs")->get("grant")->s;
    lic::Expect e;
    e.issuer = doc.get("issuer")->s;
    e.product = doc.get("product")->s;
    e.kind = "service_lease";
    e.installationId = first->get("store")->get("installationId")->s;
    e.hostHash = doc.get("hostHash")->s;
    auto reason = [&](const std::string& jws, const lic::Expect& x) {
        const lic::ProofCheck r = lic::verify_proof(ks, jws, x);
        return r.ok ? std::string("ok") : r.reason;
    };
    CHECK_EQ(reason(lease, e), std::string("ok"));
    lic::Expect slash = e;
    slash.issuer += "/";
    CHECK_EQ(reason(lease, slash), std::string("ok"));  // abschließender Schrägstrich zählt nicht
    lic::Expect x = e;
    x.issuer = "https://anders.test";
    CHECK_EQ(reason(lease, x), std::string("iss"));
    x = e;
    x.product = "anderes";
    CHECK_EQ(reason(lease, x), std::string("product"));
    x = e;
    x.kind = "version_grant";
    CHECK_EQ(reason(lease, x), std::string("kind"));
    CHECK_EQ(reason(grant, x), std::string("ok"));
    x = e;
    x.installationId = "andere";
    CHECK_EQ(reason(lease, x), std::string("installation"));
    x = e;
    x.hostHash = std::string(64, '0');
    CHECK_EQ(reason(lease, x), std::string("host"));
    x = e;
    x.kind.clear();
    x.installationId.clear();
    x.hostHash.clear();
    CHECK_EQ(reason(lease, x), std::string("ok"));
    // Zerlegung
    const size_t a = lease.find('.'), b = lease.rfind('.');
    CHECK_EQ(reason(lease.substr(0, b), e), std::string("format"));  // zwei Teile
    CHECK_EQ(reason(lease + ".x", e), std::string("format"));        // vier Teile
    CHECK_EQ(reason(lease.substr(0, b + 1), e), std::string("format"));  // leere Signatur
    CHECK_EQ(reason(lease + "=", e), std::string("format"));        // Padding
    CHECK_EQ(reason("e30" + lease.substr(a), e), std::string("format"));  // Kopf {}
    CHECK_EQ(reason("W10" + lease.substr(a), e), std::string("format"));  // Kopf []
    CHECK_EQ(reason(std::string(lic::kMaxJwsBytes + 1, 'a'), e), std::string("format"));
    // Kopfregeln
    auto with_head = [&](const std::string& head) { return lic::base64url_encode(head) + lease.substr(a); };
    CHECK_EQ(reason(with_head(R"({"alg":"none","typ":"schall-license+jws","kid":"test-fm-1"})"), e), std::string("alg"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS512","typ":"schall-license+jws","kid":"test-fm-1"})"), e), std::string("alg"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"JWT","kid":"test-fm-1"})"), e), std::string("typ"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"schall-license+jws"})"), e), std::string("kid"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"schall-license+jws","kid":"test-fm-1","crit":["exp"]})"), e),
             std::string("crit"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"schall-license+jws","kid":"test-fm-1","crit":null})"), e),
             std::string("crit"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"schall-license+jws","kid":"test-unbekannt"})"), e), std::string("kid"));
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"schall-license+jws","kid":7})"), e), std::string("kid"));
    // Kopf verändert, Signatur passt nicht mehr
    CHECK_EQ(reason(with_head(R"({"alg":"RS256","typ":"schall-license+jws","kid":"test-fm-1"})"), e), std::string("signature"));
    // Ein Bit der Signatur gekippt
    std::string sig;
    CHECK(lic::base64url_decode_strict(lease.substr(b + 1), sig));
    sig[sig.size() / 2] = static_cast<char>(sig[sig.size() / 2] ^ 1);
    CHECK_EQ(reason(lease.substr(0, b + 1) + lic::base64url_encode(sig), e), std::string("signature"));
    JV claims;
    CHECK(lic::peek_claims(lease, claims) && lic::claim_string(claims, "kind") == "service_lease");
}

// PT4/PT5: alle Testvektoren (Modelle, Fristgrenzen, state_seq, Widerruf, Zeituntergrenze, Bindung)
void test_vectors(const JV& doc) {
    const lic::KeySet defaults = keys_of(*doc.get("keys"));
    int run = 0, same = 0, configInvalid = 0;
    for (const auto& c : doc.get("cases")->items) {
        const std::string name = c.get("name")->s;
        lic::VerifyInput in;
        in.issuer = doc.get("issuer")->s;
        in.product = doc.get("product")->s;
        in.now = c.get("now")->integer(0);
        in.releaseSeq = c.get("releaseSeq")->integer(0);
        const JV* host = c.get("hostHash");
        in.hostHash = host && host->is(JV::Type::String) ? host->s : std::string();
        in.clockFloor = c.get("clockFloor") ? c.get("clockFloor")->integer(0) : 0;
        const JV& expected = *c.get("expected");
        ++run;
        const JV* flag = c.get("configInvalid");
        if (flag && flag->is(JV::Type::Bool) && flag->b) {
            // Schlüssel unter 3072 Bit: das Plugin weist schon das Paket ab (License.Configure)
            const bool rejected = throws_code([&] { keys_of(*c.get("keys")); }, "LICENSE_CONFIG_INVALID");
            if (rejected) ++configInvalid, ++same;
            else std::printf("   Vektor %s: Paket nicht abgewiesen\n", name.c_str());
            continue;
        }
        lic::KeySet own;
        const bool custom = c.get("keys") != nullptr;
        if (custom) own = keys_of(*c.get("keys"));
        const lic::KeySet& ks = custom ? own : defaults;
        std::string got;
        try {
            got = canon(lic::evaluate(*c.get("store"), ks, in));
        } catch (const gfm::Error& err) {
            got = err.code == std::string("LICENSE_STORE_INVALID") ? R"({"error":"store_invalid"})" : std::string("Fehler ") + err.code;
        }
        const std::string want = canon(expected);
        if (got == want) {
            ++same;
        } else {
            std::printf("   Vektor %s weicht ab\n     erwartet %s\n     erhalten %s\n", name.c_str(), want.c_str(), got.c_str());
        }
    }
    CHECK(run >= 72);
    CHECK_EQ(same, run);
    CHECK_EQ(configInvalid, 1);
    std::printf("   Lizenz-Testvektoren: %d von %d gleich der Referenz des Servers\n", same, run);
}

// PT6: Anfragen bauen, Antworten prüfen (Nachweise aus den Testvektoren, Nonce und Bindung wie vom Server)
const JV& vcase(const JV& doc, const std::string& name) {
    for (const auto& c : doc.get("cases")->items)
        if (c.get("name")->s == name) return c;
    std::printf("   Vektor %s fehlt\n", name.c_str());
    std::abort();
}

std::string header_of(const lic::Request& r, const std::string& name) {
    for (const auto& h : r.headers)
        if (h.first == name) return h.second;
    return {};
}

std::string err_detail(const std::function<void()>& f, std::string& code) {
    try {
        f();
    } catch (const gfm::Error& e) {
        code = e.code;
        return e.detail;
    }
    code = "kein Fehler";
    return {};
}

void test_protocol(const JV& doc) {
    const std::string issuer = doc.get("issuer")->s, product = doc.get("product")->s, host = doc.get("hostHash")->s;
    const std::string spki = doc.get("keys")->get("test-fm-1")->s;
    auto package = [&](const std::string& iss, const std::string& kid, const std::string& extra) {
        return gfm::json::parse("{\"format\":\"gfm-license-integration\",\"version\":1,\"issuer\":" + gfm::json::quote(iss) +
                                ",\"audience\":\"schall-filemaker-license-client\",\"product\":" + gfm::json::quote(product) +
                                ",\"productName\":\"Testlösung\",\"environment\":\"testing\",\"keys\":{" + gfm::json::quote(kid) + ":" +
                                gfm::json::quote(spki) + "}" + extra + "}");
    };
    // Paket
    const lic::Package p = lic::parse_package(package(issuer + "/", "test-fm-1", ""));
    CHECK_EQ(p.issuer, issuer);
    CHECK(p.testKeysOnly && p.keys.size() == 1 && p.productName == "Testlösung");
    const lic::KeySet ks = lic::keyset_of(p);
    CHECK(lic::parse_package(package("http://127.0.0.1:8090", "test-fm-1", "")).issuer == "http://127.0.0.1:8090");
    CHECK(throws_code([&] { lic::parse_package(package("http://127.0.0.1:8090", "dienst-2026", "")); }, "LICENSE_CONFIG_INVALID"));
    CHECK(throws_code([&] { lic::parse_package(package("http://lizenz.example", "test-fm-1", "")); }, "LICENSE_CONFIG_INVALID"));
    CHECK(throws_code([&] { lic::parse_package(package("https://a.test/x/../y", "test-fm-1", "")); }, "LICENSE_CONFIG_INVALID"));
    CHECK(throws_code([&] { lic::parse_package(package("https://a.test:99999", "test-fm-1", "")); }, "LICENSE_CONFIG_INVALID"));
    CHECK(throws_code([&] { lic::parse_package(package("https://a.test?x=1", "test-fm-1", "")); }, "LICENSE_CONFIG_INVALID"));
    CHECK(lic::parse_package(package("https://lizenz.example:8443/kunde", "dienst-2026", "")).issuer == "https://lizenz.example:8443/kunde");
    for (const char* bad : {R"({"format":"gfm-license-vectors","version":1})", R"({"format":"gfm-license-integration","version":2})",
                            R"({"format":"gfm-license-integration","version":1,"audience":"schall-license-client"})"}) {
        CHECK(throws_code([&] { lic::parse_package(gfm::json::parse(bad)); }, "LICENSE_CONFIG_INVALID"));
    }
    CHECK(throws_code([&] { lic::parse_package(gfm::json::parse(R"({"format":"gfm-license-integration","version":1,"audience":"schall-filemaker-license-client","product":"p","issuer":"https://a.test","keys":{}})")); },
                      "LICENSE_CONFIG_INVALID"));

    // Kennungen und Zufall
    std::map<std::string, int> seen;
    for (int i = 0; i < 500; ++i) {
        const std::string n = lic::new_nonce(), u = lic::new_uuid_v4();
        std::string raw;
        CHECK(n.size() == 24 && lic::base64url_decode_strict(n, raw) && raw.size() == 18);
        CHECK(lic::is_uuid_v4(u));
        seen[n]++;
        seen[u]++;
    }
    CHECK_EQ(seen.size(), size_t(1000));
    CHECK(!lic::is_uuid_v4("3F2C8A1E-5B7D-4C2A-9E1F-000000000001"));  // nur klein
    CHECK(!lic::is_uuid_v4("3f2c8a1e-5b7d-1c2a-9e1f-000000000001"));  // Version 1
    CHECK(!lic::is_uuid_v4("3f2c8a1e-5b7d-4c2a-7e1f-000000000001"));  // Variante
    CHECK(lic::is_activation_id("act_01JF0000000000000000000085"));
    CHECK(!lic::is_activation_id("act_01jf0000000000000000000085"));
    CHECK(!lic::is_activation_id("act_01JF000000000000000000008U"));

    // Installation
    lic::Installation in;
    in.installationId = "3f2c8a1e-5b7d-4c2a-9e1f-000000000001";
    in.mode = "single";
    in.hostHash = host;
    in.solutionVersion = "1.2.0";
    in.releaseSeq = 120;
    in.filemakerVersion = "26.1.2";
    in.os = "mac";
    in.pluginVersion = "0.16.0";
    in.locale = "de_DE";
    in.hostLabel = "Büro-Mac „Empfang“";
    lic::check_installation(in, true);
    auto bad_field = [&](std::function<void(lic::Installation&)> change, bool activation) {
        lic::Installation x = in;
        change(x);
        std::string code;
        const std::string d = err_detail([&] { lic::check_installation(x, activation); }, code);
        return code == "INVALID_PARAMETER" ? gfm::json::parse(d).get("field")->s : code;
    };
    CHECK_EQ(bad_field([](lic::Installation& x) { x.installationId = "3F2C8A1E-5B7D-4C2A-9E1F-000000000001"; }, true), std::string("installationId"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.hostHash = std::string(64, 'G'); }, true), std::string("hostHash"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.mode = "cloud"; }, true), std::string("mode"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.mode = "cloud"; }, false), std::string("kein Fehler"));  // Prüfen sendet keinen mode
    CHECK_EQ(bad_field([](lic::Installation& x) { x.locale = "deutsch"; }, true), std::string("locale"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.locale = "de-CH-x"; }, true), std::string("locale"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.locale = "zh_Hant_TW"; }, true), std::string("kein Fehler"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.hostLabel = "Zeile\neins"; }, true), std::string("hostLabel"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.hostLabel = std::string(60, 'a'); for (int i = 0; i < 60; ++i) x.hostLabel += "ä"; }, true),
             std::string("kein Fehler"));  // 120 Zeichen, 180 Bytes
    CHECK_EQ(bad_field([](lic::Installation& x) { x.hostLabel = std::string(121, 'a'); }, true), std::string("hostLabel"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.solutionVersion = "1.2 beta"; }, true), std::string("solution.version"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.filemakerVersion = "Pro 26.1.2"; }, true), std::string("kein Fehler"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.os = "android"; }, true), std::string("os"));
    CHECK_EQ(bad_field([](lic::Installation& x) { x.releaseSeq = 4294967296LL; }, true), std::string("releaseSeq"));

    // Anfragen
    const lic::Request a = lic::activate_request(p, "SCH-LIC-TEST.0001", in);
    CHECK_EQ(a.url, issuer + "/v1/filemaker/activations");
    CHECK(a.method == "POST" && a.op == "activate");
    CHECK_EQ(header_of(a, "Content-Type"), std::string("application/json"));
    CHECK_EQ(header_of(a, "Accept"), std::string("application/json"));
    CHECK(lic::is_uuid_v4(header_of(a, "X-Request-Id")) && header_of(a, "X-Request-Id") == a.requestId);
    CHECK(header_of(a, "X-Request-Nonce") == a.nonce && a.nonce.size() == 24);
    CHECK(lic::is_uuid_v4(a.idempotencyKey) && header_of(a, "Idempotency-Key") == a.idempotencyKey);
    const JV ab = gfm::json::parse(a.body);
    CHECK_EQ(ab.get("product_key")->s, product);
    CHECK_EQ(ab.get("license_key")->s, std::string("SCH-LIC-TEST.0001"));
    const JV* ai = ab.get("installation");
    CHECK(ai && ai->get("mode")->s == "single" && ai->get("os")->s == "mac" && ai->get("locale")->s == "de_DE");
    CHECK(ai && ai->get("release_seq")->s == "120" && ai->get("host_label")->s == in.hostLabel && ai->get("host_hash")->s == host);
    CHECK(throws_code([&] { lic::activate_request(p, "SCH LIC", in); }, "INVALID_PARAMETER"));
    CHECK(throws_code([&] { lic::activate_request(p, "", in); }, "INVALID_PARAMETER"));
    CHECK(lic::wire_headers(a, "").size() == a.headers.size());  // Aktivieren ohne Token
    const lic::Request a2 = lic::activate_request(p, "SCH-LIC-TEST.0001", in);
    CHECK(a2.nonce != a.nonce && a2.idempotencyKey != a.idempotencyKey && a2.requestId != a.requestId);

    lic::Installation vin = in;
    vin.mode = "cloud";  // wird beim Prüfen nicht gesendet
    const lic::Request v = lic::validate_request(p, "act_01JF0000000000000000000085", vin);
    CHECK_EQ(v.url, issuer + "/v1/filemaker/activations/validate");
    CHECK(v.idempotencyKey.empty() && header_of(v, "Idempotency-Key").empty());
    const JV vb = gfm::json::parse(v.body);
    CHECK(vb.get("activation_id")->s == "act_01JF0000000000000000000085" && !vb.get("license_key"));
    CHECK(!vb.get("installation")->get("mode") && !vb.get("installation")->get("os") && !vb.get("installation")->get("host_label"));
    CHECK(vb.get("installation")->get("release_seq")->s == "120");
    const auto vh = lic::wire_headers(v, "sat_test_0000000000000000");
    CHECK(vh.back().first == "Authorization" && vh.back().second == "Bearer sat_test_0000000000000000");
    CHECK(throws_code([&] { lic::wire_headers(v, ""); }, "LICENSE_NOT_ACTIVATED"));
    CHECK(throws_code([&] { lic::validate_request(p, "act_x", vin); }, "INVALID_PARAMETER"));

    const lic::Request d = lic::deactivate_request(p, "act_01JF0000000000000000000085", in.installationId);
    CHECK_EQ(d.url, issuer + "/v1/filemaker/activations/deactivate");
    CHECK(lic::is_uuid_v4(d.idempotencyKey));
    CHECK_EQ(d.body, std::string("{\"product_key\":\"") + product +
                         "\",\"activation_id\":\"act_01JF0000000000000000000085\",\"installation_id\":\"" + in.installationId + "\"}");

    // Wiederholung: offener Vorgang unverändert zurück
    lic::Request back;
    long long created = 0;
    CHECK(lic::pending_from_json(lic::pending_to_json(a, 1768046400), back, created));
    CHECK(created == 1768046400 && back.body == a.body && back.nonce == a.nonce && back.idempotencyKey == a.idempotencyKey &&
          back.requestId == a.requestId && back.url == a.url && back.headers == a.headers && back.op == "activate");
    CHECK(!lic::pending_from_json(lic::pending_to_json(v, 1), back, created));  // Prüfen ist nie offen
    CHECK(!lic::pending_from_json("{}", back, created));
    CHECK(!lic::pending_from_json("kein json", back, created));

    // Antworten aus echten Nachweisen
    const JV& gueltig = vcase(doc, "kauf/gueltig");
    const std::string lease = gueltig.get("store")->get("proofs")->get("lease")->s;
    const std::string grant = gueltig.get("store")->get("proofs")->get("grant")->s;
    JV lc;
    lic::peek_claims(lease, lc);
    lic::Request ra = a;
    ra.nonce = lic::claim_string(lc, "request_nonce");
    const std::string act = lic::claim_string(lc, "activation_id");
    const std::string urlKey = lic::base64url_encode(std::string(32, '\x07'));
    auto activation_body = [&](const std::string& l, const std::string& g, const std::string& token, const std::string& key) {
        return gfm::json::object({{"data", gfm::json::object({{"activation_id", gfm::json::quote(act)},
                                                              {"installation_token", gfm::json::quote(token)},
                                                              {"url_key", gfm::json::quote(key)},
                                                              {"service_lease_jws", gfm::json::quote(l)},
                                                              {"version_grant_jws", g.empty() ? "null" : gfm::json::quote(g)},
                                                              {"revocation_notice_jws", "null"},
                                                              {"server_time", "\"2026-01-10T12:00:00Z\""}})},
                                  {"request_id", gfm::json::quote(a.requestId)}});
    };
    const std::string token = "sat_TESTTOKEN_0123456789abcdef";
    const lic::Outcome o = lic::read_response(p, ks, ra, in, 201, activation_body(lease, grant, token, urlKey), nullptr);
    CHECK(o.token == token && o.urlKey == urlKey && o.activationId == act && !o.revoked);
    CHECK(o.store.get("proofs")->get("lease")->s == lease && o.store.get("proofs")->get("grant")->s == grant);
    CHECK(o.store.get("proofs")->get("revocation")->is(JV::Type::Null));
    CHECK(o.store.get("stateSeq")->s == "2" && o.store.get("mode")->s == "single" && o.store.get("serverTime")->s == "2026-01-10T12:00:00Z");
    CHECK(o.store.get("installationId")->s == in.installationId && o.store.get("activationId")->s == act);
    // Der neue store ergibt dieselbe Auswertung wie der Vektor
    lic::VerifyInput vi;
    vi.issuer = issuer;
    vi.product = product;
    vi.now = gueltig.get("now")->integer(0);
    vi.releaseSeq = gueltig.get("releaseSeq")->integer(0);
    vi.hostHash = host;
    CHECK_EQ(canon(lic::evaluate(o.store, ks, vi)), canon(*gueltig.get("expected")));
    const lic::StoreInfo si = lic::read_store(p, o.store);
    CHECK(si.installationId == in.installationId && si.activationId == act && si.mode == "single");

    auto failure = [&](const lic::Request& r, const lic::Installation& x, int status, const std::string& body, const JV* prev,
                       std::string& code) { return err_detail([&] { lic::read_response(p, ks, r, x, status, body, prev); }, code); };
    std::string code;
    auto reason_of = [](const std::string& detail) { return detail.empty() ? std::string() : gfm::json::parse(detail).get("reason")->s; };
    // falsche Nonce, fremde Installation, fremder Rechner, manipulierte Signatur, WordPress-Zielgruppe
    CHECK_EQ(reason_of(failure(a, in, 201, activation_body(lease, grant, token, urlKey), nullptr, code)), std::string("nonce"));
    CHECK_EQ(code, std::string("LICENSE_RESPONSE_INVALID"));
    lic::Installation other = in;
    other.installationId = "3f2c8a1e-5b7d-4c2a-9e1f-0000000000ff";
    CHECK_EQ(reason_of(failure(ra, other, 201, activation_body(lease, grant, token, urlKey), nullptr, code)), std::string("installation"));
    other = in;
    other.hostHash = std::string(64, 'a');
    CHECK_EQ(reason_of(failure(ra, other, 201, activation_body(lease, grant, token, urlKey), nullptr, code)), std::string("host"));
    std::string tampered = lease;
    tampered[tampered.size() - 20] = tampered[tampered.size() - 20] == 'A' ? 'B' : 'A';
    CHECK_EQ(reason_of(failure(ra, in, 201, activation_body(tampered, grant, token, urlKey), nullptr, code)), std::string("signature"));
    CHECK_EQ(reason_of(failure(ra, in, 201, activation_body(grant, "", token, urlKey), nullptr, code)), std::string("kind"));
    std::string tamperedGrant = grant;
    tamperedGrant[tamperedGrant.size() - 20] = tamperedGrant[tamperedGrant.size() - 20] == 'A' ? 'B' : 'A';
    const std::string grantFail = failure(ra, in, 201, activation_body(lease, tamperedGrant, token, urlKey), nullptr, code);
    CHECK(reason_of(grantFail) == "signature" && gfm::json::parse(grantFail).get("proof")->s == "grant");
    {
        // Antwort nennt eine andere Aktivierung als der Nachweis
        std::string body = activation_body(lease, grant, token, urlKey);
        const size_t at = body.find(act);
        body.replace(at, act.size(), "act_01JF0000000000000000000099");
        CHECK_EQ(reason_of(failure(ra, in, 201, body, nullptr, code)), std::string("activation"));
    }
    const std::string wpLease = vcase(doc, "kauf/wordpress-zielgruppe").get("store")->get("proofs")->get("lease")->s;
    CHECK_EQ(reason_of(failure(ra, in, 201, activation_body(wpLease, "", token, urlKey), nullptr, code)), std::string("aud"));
    CHECK_EQ(reason_of(failure(ra, in, 201, activation_body(lease, grant, "tok_123456789012345678", urlKey), nullptr, code)),
             std::string("installation_token"));
    CHECK_EQ(reason_of(failure(ra, in, 201, activation_body(lease, grant, token, "QUJD"), nullptr, code)), std::string("url_key"));
    CHECK_EQ(reason_of(failure(ra, in, 202, activation_body(lease, grant, token, urlKey), nullptr, code)), std::string("status"));
    CHECK_EQ(reason_of(failure(ra, in, 200, "<html>ok</html>", nullptr, code)), std::string("format"));
    CHECK_EQ(reason_of(failure(ra, in, 200, R"({"data":[]})", nullptr, code)), std::string("format"));
    // Fehlerantworten des Servers
    const std::string inUse = R"({"error":{"code":"activation.installation_in_use","message_key":"license_installation_in_use","retryable":false,"details":{"conflict_hours":24}},"request_id":"x"})";
    JV det = gfm::json::parse(failure(ra, in, 409, inUse, nullptr, code));
    CHECK_EQ(code, std::string("LICENSE_SERVER"));
    CHECK(det.get("status")->s == "409" && det.get("code")->s == "activation.installation_in_use" &&
          det.get("messageKey")->s == "license_installation_in_use" && det.get("details")->get("conflict_hours")->s == "24");
    CHECK(det.get("retryable")->is(JV::Type::Bool) && !det.get("retryable")->b);
    det = gfm::json::parse(failure(ra, in, 503, "<html>Wartung</html>", nullptr, code));
    CHECK(code == "LICENSE_SERVER" && det.get("retryable")->b && det.get("code")->s == "http.503");
    det = gfm::json::parse(failure(ra, in, 429, R"({"error":{"code":"rate_limited","message_key":"license_rate_limited","retryable":true,"details":{}}})", nullptr, code));
    CHECK(code == "LICENSE_SERVER" && det.get("retryable")->b && det.get("code")->s == "rate_limited");
    det = gfm::json::parse(failure(ra, in, 400, R"({"error":{"code":"request.invalid","details":[]}})", nullptr, code));
    CHECK(code == "LICENSE_SERVER" && det.get("details")->is(JV::Type::Object) && det.get("messageKey")->is(JV::Type::Null));

    // Prüfen: neuer Lease ersetzt alle Nachweise
    const JV& miete = vcase(doc, "miete/bezahlt-1s-davor");
    JV mc;
    lic::peek_claims(miete.get("store")->get("proofs")->get("lease")->s, mc);
    lic::Installation min = in;
    min.installationId = miete.get("store")->get("installationId")->s;
    lic::Request rv = lic::validate_request(p, miete.get("store")->get("activationId")->s, min);
    rv.nonce = lic::claim_string(mc, "request_nonce");
    const std::string validateBody = gfm::json::object({{"data", gfm::json::object({{"activation_id", gfm::json::quote(lic::claim_string(mc, "activation_id"))},
                                                                                   {"service_lease_jws", gfm::json::quote(miete.get("store")->get("proofs")->get("lease")->s)},
                                                                                   {"version_grant_jws", "null"},
                                                                                   {"revocation_notice_jws", "null"},
                                                                                   {"server_time", "\"2026-02-05T12:00:00Z\""}})}});
    const lic::Outcome ov = lic::read_response(p, ks, rv, min, 200, validateBody, miete.get("store"));
    CHECK(ov.token.empty() && ov.store.get("mode")->s == "server" && ov.store.get("proofs")->get("grant")->is(JV::Type::Null));
    CHECK(throws_code([&] { lic::read_response(p, ks, rv, min, 200, validateBody, nullptr); }, "LICENSE_RESPONSE_INVALID"));
    CHECK(throws_code([&] { lic::read_response(p, ks, rv, min, 201, validateBody, miete.get("store")); }, "LICENSE_RESPONSE_INVALID"));

    // Widerruf beim Prüfen (403 mit data) und Lösen (200)
    const JV& wcase = vcase(doc, "widerruf/neuer-als-lease");
    const std::string revocation = wcase.get("store")->get("proofs")->get("revocation")->s;
    JV rc;
    lic::peek_claims(revocation, rc);
    JV previous = *wcase.get("store");
    for (auto& m : previous.members)
        if (m.first == "proofs")
            for (auto& q : m.second.members)
                if (q.first == "revocation") q.second = JV();
    lic::Installation win = in;
    win.installationId = wcase.get("store")->get("installationId")->s;
    lic::Request rw = lic::validate_request(p, wcase.get("store")->get("activationId")->s, win);
    rw.nonce = lic::claim_string(rc, "request_nonce");
    const std::string revokedBody = R"({"error":{"code":"activation.revoked","message_key":"license_activation_revoked","retryable":false,"details":{"reason":"customer_deactivated"}},"data":{"revocation_notice_jws":)" +
                                    gfm::json::quote(revocation) + R"(,"server_time":"2026-01-10T14:00:00Z"},"request_id":"x"})";
    const lic::Outcome orv = lic::read_response(p, ks, rw, win, 403, revokedBody, &previous);
    CHECK(orv.revoked && orv.store.get("proofs")->get("revocation")->s == revocation);
    CHECK(orv.store.get("proofs")->get("lease")->s == wcase.get("store")->get("proofs")->get("lease")->s);  // Lease bleibt
    CHECK(orv.store.get("stateSeq")->s == "3");
    vi.now = wcase.get("now")->integer(0);
    vi.releaseSeq = 100;
    CHECK_EQ(canon(lic::evaluate(orv.store, ks, vi)), canon(*wcase.get("expected")));
    lic::Request rd = lic::deactivate_request(p, wcase.get("store")->get("activationId")->s, win.installationId);
    rd.nonce = rw.nonce;
    const std::string deactivateBody = R"({"data":{"revocation_notice_jws":)" + gfm::json::quote(revocation) + "}}";
    CHECK(lic::read_response(p, ks, rd, win, 200, deactivateBody, &previous).revoked);
    CHECK(throws_code([&] { lic::read_response(p, ks, rd, win, 200, R"({"data":{"revocation_notice_jws":null}})", &previous); },
                      "LICENSE_RESPONSE_INVALID"));
    // 403 beim Aktivieren ist immer ein Fehler, auch mit data
    CHECK(throws_code([&] { lic::read_response(p, ks, ra, in, 403, revokedBody, nullptr); }, "LICENSE_SERVER"));

    // store der Lösung
    CHECK(throws_code([&] { lic::read_store(p, gfm::json::parse("{}")); }, "LICENSE_STORE_INVALID"));
    CHECK(throws_code([&] { lic::read_store(p, *vcase(doc, "kauf/speicher-fremdes-produkt").get("store")); }, "LICENSE_STORE_INVALID"));
}

// PT7: Maschinenkennung, Host-Hash, Dateispeicher; Schlüsselbund nur mit GFM_TEST_KEYCHAIN=1 (schreibt in den
// Anmelde-Schlüsselbund und löscht den Eintrag wieder)
void test_host_and_store() {
    const std::string id = lic::machine_id();
    CHECK(id.size() >= 16 && id == lic::machine_id());
    const std::string h1 = lic::host_hash("https://a.test", "p1", id), h2 = lic::host_hash("https://a.test", "p2", id),
                      h3 = lic::host_hash("https://b.test", "p1", id);
    CHECK(lic::is_host_hash(h1) && h1 == lic::host_hash("https://a.test", "p1", id));
    CHECK(h1 != h2 && h1 != h3 && h2 != h3);
    CHECK(h1.find(id) == std::string::npos);
    CHECK_EQ(lic::host_hash("https://a.test", "p1", "test:rechner-1"),
             gfm::sha256_hex("gfm-license-host:v1\nhttps://a.test\np1\ntest:rechner-1"));
    const std::string acc = lic::secret_account("https://a.test", "p1", "3f2c8a1e-5b7d-4c2a-9e1f-000000000001");
    CHECK(lic::is_host_hash(acc) && acc != lic::secret_account("https://a.test", "p2", "3f2c8a1e-5b7d-4c2a-9e1f-000000000001"));

    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("gfm-lizenz-test-" + lic::base64url_encode(lic::random_bytes(6))) / "license";
    auto store = lic::open_file_store(dir.u8string());
    CHECK_EQ(store->kind(), std::string("file"));
    std::string value;
    CHECK(!store->read(acc, value));
    store->write(acc, "{\"token\":\"sat_eins\"}");
    CHECK(store->read(acc, value) && value == "{\"token\":\"sat_eins\"}");
    store->write(acc, "{\"token\":\"sat_zwei\"}");
    CHECK(store->read(acc, value) && value == "{\"token\":\"sat_zwei\"}");
    std::error_code ec;
    CHECK((fs::status(dir / (acc + ".json"), ec).permissions() & fs::perms::all) == (fs::perms::owner_read | fs::perms::owner_write));
    CHECK((fs::status(dir, ec).permissions() & fs::perms::all) == fs::perms::owner_all);
    int files = 0;
    for (const auto& e : fs::directory_iterator(dir, ec)) files += e.is_regular_file() ? 1 : 0;
    CHECK_EQ(files, 1);  // keine Reste vom atomaren Schreiben
    CHECK(throws_code([&] { store->write("../x", "y"); }, "LICENSE_SECRET_STORE"));
    CHECK(throws_code([&] { store->read("ABC", value); }, "LICENSE_SECRET_STORE"));
    store->erase(acc);
    store->erase(acc);  // zweimal ist kein Fehler
    CHECK(!store->read(acc, value));
    // Aufteilen großer Einträge (Windows-Systemspeicher: 2560 Bytes je Eintrag); hier 100 Bytes, höchstens 4 Teile
    {
        const fs::path pdir = dir.parent_path() / "teile";
        auto parted = lic::parted_store(lic::open_file_store(pdir.u8string()), 100, 4);
        auto zahl = [&] {
            int n = 0;
            for (const auto& e : fs::directory_iterator(pdir, ec)) n += e.is_regular_file() ? 1 : 0;
            return n;
        };
        const std::string klein(60, 'k'), gross = std::string(150, 'a') + std::string(100, 'b'), voll(385, 'v');
        parted->write(acc, klein);
        CHECK(parted->read(acc, value) && value == klein);
        CHECK_EQ(zahl(), 1);
        parted->write(acc, gross);
        CHECK(parted->read(acc, value) && value == gross);
        CHECK_EQ(zahl(), 3);  // Kopf + zwei Teile
        CHECK(store->read(acc, value) == false);  // anderer Ordner
        parted->write(acc, klein);  // wieder klein: alte Teile weg
        CHECK(parted->read(acc, value) && value == klein);
        CHECK_EQ(zahl(), 1);
        parted->write(acc, voll);  // genau die Grenze: 85 + 3 × 100
        CHECK(parted->read(acc, value) && value == voll);
        CHECK_EQ(zahl(), 4);
        CHECK(throws_code([&] { parted->write(acc, voll + "x"); }, "LICENSE_SECRET_STORE"));
        CHECK(parted->read(acc, value) && value == voll);  // zu großer Eintrag ändert nichts
        parted->write(acc, gross);
        CHECK_EQ(zahl(), 3);
        for (const auto& e : fs::directory_iterator(pdir, ec))  // einen Teil entfernen: Eintrag gilt als nicht vorhanden
            if (e.path().stem().string() != acc) { fs::remove(e.path(), ec); break; }
        CHECK(!parted->read(acc, value));
        parted->erase(acc);
        CHECK_EQ(zahl(), 0);
        CHECK(!parted->read(acc, value));
    }
    fs::remove_all(dir.parent_path(), ec);
    CHECK(throws_code([&] { lic::open_secret_store("cloud", false, dir.u8string()); }, "INVALID_PARAMETER"));
    CHECK_EQ(lic::open_secret_store("auto", true, dir.u8string())->kind(), std::string("file"));  // FileMaker Server
#if defined(__APPLE__)
    CHECK_EQ(lic::open_secret_store("auto", false, dir.u8string())->kind(), std::string("keychain"));
    CHECK_EQ(lic::open_secret_store("credential", false, dir.u8string())->kind(), std::string("keychain"));  // gleichwertig
    CHECK_EQ(lic::open_secret_store("keychain", false, dir.u8string())->kind(), std::string("keychain"));
    if (const char* k = std::getenv("GFM_TEST_KEYCHAIN"); k && std::string(k) == "1") {
        auto kc = lic::open_system_store();
        const std::string a = lic::secret_account("https://selbsttest.invalid", "gfm-selbsttest", lic::new_uuid_v4());
        CHECK(!kc->read(a, value));
        kc->write(a, "eins");
        CHECK(kc->read(a, value) && value == "eins");
        kc->write(a, "zwei");
        CHECK(kc->read(a, value) && value == "zwei");
        kc->erase(a);
        CHECK(!kc->read(a, value));
        std::printf("   Schlüsselbund-Rundlauf: geschrieben, gelesen, ersetzt, gelöscht\n");
    }
#endif
}

// ---- Verkauf (M2): PT8–PT11 aus LIZENZSERVER-M2.md 4.6 -----------------------------------------------------------

// PT9 (Teil 1): Kodierung, kanonische Abfrage, Kaufbindung, HMAC
void test_sales_basics(const JV& doc) {
    CHECK_EQ(lic::rfc3986("AZaz09-_.~"), std::string("AZaz09-_.~"));
    CHECK_EQ(lic::rfc3986("a b+c/d?e&f=g#h%"), std::string("a%20b%2Bc%2Fd%3Fe%26f%3Dg%23h%25"));
    CHECK_EQ(lic::rfc3986("groß ä"), std::string("gro%C3%9F%20%C3%A4"));
    CHECK_EQ(lic::canonical_query({{"b", "2"}, {"a", "1"}, {"sig", "x"}, {"Z", "0"}}), std::string("Z=0&a=1&b=2"));
    CHECK_EQ(lic::canonical_query({{"a", "1"}, {"a", "2"}}), std::string("a=2"));  // wie PHP: der letzte gilt
    CHECK_EQ(lic::canonical_query({}), std::string());
    CHECK_EQ(lic::canonical_request("/p", {{"x", ""}}), std::string("GET\n/p\nx="));
    std::map<std::string, int> seen;
    for (int i = 0; i < 300; ++i) {
        const std::string k = lic::new_purchase_key(), s = lic::new_purchase_secret();
        std::string raw;
        CHECK(lic::is_purchase_key(k) && k.size() == 30);
        CHECK(s.size() == 43 && lic::base64url_decode_strict(s, raw) && raw.size() == 32);
        seen[k]++;
        seen[s]++;
    }
    CHECK_EQ(seen.size(), size_t(600));
    CHECK(!lic::is_purchase_key("pur_0123456789ABCDEFGHJKMNPQRI"));  // I gehört nicht zu Crockford
    CHECK(!lic::is_purchase_key("pur_0123456789abcdefghjkmnpqrs"));
    CHECK(!lic::is_purchase_key("buy_0123456789ABCDEFGHJKMNPQRS"));
    CHECK(lic::is_plan_key("kauf-pro") && lic::is_plan_key("a") && lic::is_plan_key(std::string(64, 'x')));
    CHECK(!lic::is_plan_key("") && !lic::is_plan_key("-kauf") && !lic::is_plan_key("Kauf") && !lic::is_plan_key("kauf pro") &&
          !lic::is_plan_key(std::string(65, 'x')) && !lic::is_plan_key("kauf/../x"));
    int n = 0;
    for (const auto& c : doc.get("purchase")->items) {
        CHECK_EQ(lic::sha256_hex(c.get("secret")->s), c.get("h")->s);
        ++n;
    }
    CHECK(n >= 2);
    CHECK_EQ(lic::sha256_hex(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    // HMAC-SHA256 nach RFC 4231, Fall 2
    CHECK_EQ(lic::hmac_sha256_hex("Jefe", "what do ya want for nothing?"),
             std::string("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
}

// PT9 (Teil 2): signierte Adressen gleich dem Server (Upgrade, Lizenzportal) und Kauflink
void test_sales_urls(const JV& doc, const lic::Package& p) {
    int n = 0;
    for (const auto& c : doc.get("urls")->items) {
        const std::string name = c.get("name")->s;
        lic::Query base;
        for (const auto& kv : c.get("base")->items) base.emplace_back(kv.items[0].s, kv.items[1].s);
        const long long now = c.get("now")->integer(0);
        lic::Query full = base;
        full.emplace_back("akt", c.get("activationId")->s);
        full.emplace_back("exp", std::to_string(now + lic::kSignedUrlSeconds));
        full.emplace_back("nonce", c.get("nonce")->s);
        const std::string canonical = lic::canonical_request(c.get("path")->s, full);
        if (canonical != c.get("canonical")->s) std::printf("   %s: kanonisch abweichend\n", name.c_str());
        CHECK_EQ(canonical, c.get("canonical")->s);
        std::string key;
        CHECK(lic::base64url_decode_strict(c.get("urlKey")->s, key) && key.size() == 32);
        CHECK_EQ(lic::hmac_sha256_hex(key, canonical), c.get("sig")->s);
        const std::string url = lic::signed_url(p, c.get("path")->s, base, c.get("activationId")->s, c.get("urlKey")->s, now, c.get("nonce")->s);
        if (url != c.get("url")->s) std::printf("   %s: Adresse abweichend\n", name.c_str());
        CHECK_EQ(url, c.get("url")->s);
        ++n;
    }
    CHECK(n >= 4);
    const JV& c0 = doc.get("urls")->items[0];
    const std::string act = c0.get("activationId")->s, key = c0.get("urlKey")->s;
    const std::string u1 = lic::signed_url(p, "/portal/lizenz", {{"bereich", "status"}}, act, key, 1768046400);
    const std::string u2 = lic::signed_url(p, "/portal/lizenz", {{"bereich", "status"}}, act, key, 1768046400);
    CHECK(u1 != u2);  // neue Nonce je Adresse
    CHECK(u1.find("exp=1768047300") != std::string::npos && u1.find("&sig=") != std::string::npos);
    CHECK(throws_code([&] { lic::signed_url(p, "/portal/lizenz", {}, "act_x", key, 0); }, "LICENSE_NOT_ACTIVATED"));
    CHECK(throws_code([&] { lic::signed_url(p, "/portal/lizenz", {}, act, "", 0); }, "LICENSE_NOT_ACTIVATED"));
    CHECK(throws_code([&] { lic::signed_url(p, "/portal/lizenz", {}, act, lic::base64url_encode(std::string(16, 'k')), 0); },
                      "LICENSE_NOT_ACTIVATED"));
    CHECK_EQ(lic::checkout_url(p, "kauf", {{"kauf", "pur_0123456789ABCDEFGHJKMNPQRS"}, {"inst", "i"}, {"h", "ab"}, {"gutschein", "FM START"}}),
             p.issuer + "/kaufen/" + p.product + "/kauf?gutschein=FM%20START&h=ab&inst=i&kauf=pur_0123456789ABCDEFGHJKMNPQRS");
    CHECK_EQ(lic::checkout_url(p, "team", {}), p.issuer + "/kaufen/" + p.product + "/team");
    CHECK(throws_code([&] { lic::checkout_url(p, "../admin", {}); }, "INVALID_PARAMETER"));
}

// PT8: Katalog prüfen (Signatur, Art, Produkt, Zielgruppe, Uhrtoleranz)
void test_sales_catalog(const JV& doc, const lic::Package& p, const lic::KeySet& ks) {
    int n = 0;
    for (const auto& c : doc.get("catalog")->items) {
        const std::string name = c.get("name")->s;
        const long long now = c.get("now")->integer(0);
        std::string code;
        const std::string detail = err_detail([&] {
            const JV claims = lic::verify_catalog(p, ks, c.get("jws")->s, now);
            long long seq = 0;
            CHECK(lic::claim_int(claims, "catalog_seq", seq) && seq == c.get("catalogSeq")->integer(-1));
            std::vector<std::string> plans, want;
            for (const auto& pl : lic::claim(claims, "plans")->items) plans.push_back(lic::claim_string(pl, "plan_key"));
            for (const auto& w : c.get("plans")->items) want.push_back(w.s);
            CHECK(plans == want);
        }, code);
        const bool ok = c.get("ok")->b;
        if (ok != (code == "kein Fehler")) std::printf("   %s: erwartet %s, erhalten %s\n", name.c_str(), ok ? "gültig" : "ungültig", code.c_str());
        CHECK(ok == (code == "kein Fehler"));
        if (!ok) {
            CHECK_EQ(code, std::string("LICENSE_CATALOG_INVALID"));
            CHECK_EQ(detail.empty() ? std::string() : gfm::json::parse(detail).get("reason")->s, c.get("reason")->s);
        }
        ++n;
    }
    CHECK(n >= 10);
    CHECK(throws_code([&] { lic::verify_catalog(p, ks, "", 0); }, "LICENSE_CATALOG_INVALID"));
    // Ein Katalog ist kein Nachweis: die Lizenzprüfung lehnt ihn ab
    lic::Expect e;
    e.issuer = p.issuer;
    e.product = p.product;
    CHECK_EQ(lic::verify_proof(ks, doc.get("catalog")->items[0].get("jws")->s, e).reason, std::string("kind"));
}

// PT10: offene Käufe im sicheren Speicher (anlegen, Höchstzahl, löschen, kaputte Einträge)
void test_sales_purchases() {
    std::vector<lic::OpenPurchase> list;
    auto kauf = [](int i) {
        lic::OpenPurchase p;
        p.id = lic::new_purchase_key();
        p.secret = lic::new_purchase_secret();
        p.installationId = lic::new_uuid_v4();
        p.plan = "kauf";
        p.createdAt = 1768046400 + i;
        return p;
    };
    std::vector<lic::OpenPurchase> all;
    for (int i = 0; i < 12; ++i) {
        all.push_back(kauf(i));
        lic::add_purchase(list, all.back());
    }
    CHECK_EQ(list.size(), lic::kMaxOpenPurchases);
    CHECK(list.front().id == all[2].id && list.back().id == all[11].id);  // die ältesten verdrängt
    lic::add_purchase(list, all[5]);  // derselbe Kauf nicht doppelt
    CHECK(list.size() == lic::kMaxOpenPurchases && list.back().id == all[5].id);
    const std::string text = lic::purchases_to_json(list);
    const auto back = lic::purchases_from_json(text);
    CHECK_EQ(back.size(), list.size());
    CHECK(back[0].id == list[0].id && back[0].secret == list[0].secret && back[0].installationId == list[0].installationId &&
          back[0].plan == "kauf" && back[0].createdAt == list[0].createdAt);
    CHECK(lic::remove_purchase(list, all[7].id) && !lic::remove_purchase(list, all[7].id));
    CHECK_EQ(list.size(), lic::kMaxOpenPurchases - 1);
    CHECK(lic::purchases_from_json("kein json").empty());
    CHECK(lic::purchases_from_json("{}").empty());
    CHECK(lic::purchases_from_json(R"({"v":1,"open":{}})").empty());
    // ungültige Einträge übergangen, gültige bleiben
    const std::string mixed = std::string(R"({"v":1,"open":[{"id":"pur_x","secret":"s","installationId":"i","plan":"kauf","createdAt":1},)") +
                              lic::purchases_to_json({all[0]}).substr(std::string(R"({"v":1,"open":[)").size());
    const auto m = lic::purchases_from_json(mixed);
    CHECK(m.size() == 1 && m[0].id == all[0].id);
}

// PT11: Anfragen und Antworten für Kaufabholung, Testlizenz, Angebote und Katalog (Test → Kauf: ST und FT12)
void test_sales_protocol(const JV& doc, const lic::Package& p, const lic::KeySet& ks) {
    const std::string issuer = p.issuer, product = p.product, host = doc.get("hostHash")->s;
    lic::Installation in;
    in.installationId = "3f2c8a1e-5b7d-4c2a-9e1f-000000000001";
    in.mode = "single";
    in.hostHash = host;
    in.solutionVersion = "1.2.0";
    in.releaseSeq = 120;
    in.filemakerVersion = "26.1.2";
    in.os = "mac";
    in.pluginVersion = "0.17.0";
    const std::string key = "pur_0123456789ABCDEFGHJKMNPQRS", secret = lic::base64url_encode(std::string(32, 's'));
    const lic::Request s = lic::purchase_status_request(p, key, secret, in);
    CHECK_EQ(s.url, issuer + "/v1/filemaker/purchases/status");
    CHECK(s.op == "purchase" && s.method == "POST" && lic::is_uuid_v4(s.idempotencyKey) && lic::creates_activation(s.op));
    const JV sb = gfm::json::parse(s.body);
    CHECK(sb.get("purchase_id")->s == key && sb.get("purchase_secret")->s == secret && sb.get("product_key")->s == product);
    CHECK(sb.get("installation")->get("mode")->s == "single" && sb.get("installation")->get("host_hash")->s == host);
    CHECK(lic::wire_headers(s, "").size() == s.headers.size());  // ohne Token
    CHECK(throws_code([&] { lic::purchase_status_request(p, "pur_kurz", secret, in); }, "INVALID_PARAMETER"));
    CHECK(throws_code([&] { lic::purchase_status_request(p, key, "zu-kurz", in); }, "INVALID_PARAMETER"));

    const lic::Request t = lic::trial_request(p, "test", "tester@example.test", in);
    CHECK_EQ(t.url, issuer + "/v1/filemaker/trials");
    const JV tb = gfm::json::parse(t.body);
    CHECK(t.op == "trial" && tb.get("plan_key")->s == "test" && tb.get("email")->s == "tester@example.test" && lic::is_uuid_v4(t.idempotencyKey));
    const JV tb2 = gfm::json::parse(lic::trial_request(p, "", "", in).body);
    CHECK(!tb2.get("plan_key") && !tb2.get("email"));
    CHECK(throws_code([&] { lic::trial_request(p, "Test Plan", "", in); }, "INVALID_PARAMETER"));
    CHECK(throws_code([&] { lic::trial_request(p, "", "keine-mail", in); }, "INVALID_PARAMETER"));

    const lic::Request o = lic::offers_request(p, "act_01JF0000000000000000000085", in);
    CHECK(o.url == issuer + "/v1/filemaker/offers" && o.idempotencyKey.empty() && !lic::creates_activation(o.op));
    CHECK(throws_code([&] { lic::wire_headers(o, ""); }, "LICENSE_NOT_ACTIVATED"));
    CHECK(lic::wire_headers(o, "sat_test_0000000000000000").back().first == "Authorization");
    CHECK(throws_code([&] { lic::offers_request(p, "act_x", in); }, "INVALID_PARAMETER"));

    const lic::Request c = lic::catalog_request(p, "de_DE");
    CHECK(c.method == "GET" && c.url == issuer + "/v1/public/catalog/" + product && c.body.empty());  // Engine: keine Abfrage
    CHECK_EQ(header_of(c, "Accept-Language"), std::string("de"));
    CHECK(header_of(c, "Content-Type").empty() && header_of(c, "Authorization").empty() && lic::wire_headers(c, "").size() == 3);
    CHECK(lic::catalog_request(p, "").url == issuer + "/v1/public/catalog/" + product && lic::wire_headers(lic::catalog_request(p, ""), "").size() == 2);
    CHECK(throws_code([&] { lic::catalog_request(p, "deutsch"); }, "INVALID_PARAMETER"));

    // Kaufstatus vor der Abholung
    lic::PurchaseStatus ps = lic::read_purchase_status(200, R"({"data":{"purchase":{"purchase_id":"x","status":"open","expires_at":"2026-01-11T12:00:00Z"}},"request_id":"r"})");
    CHECK(ps.status == "open" && !ps.claimed && ps.expiresAt == "2026-01-11T12:00:00Z");
    ps = lic::read_purchase_status(404, R"({"error":{"code":"purchase.unknown","message_key":"license_purchase_unknown"}})");
    CHECK(ps.status.empty());  // Fehler wertet read_response aus
    CHECK(lic::read_purchase_status(502, "<html>").status.empty());
    CHECK(throws_code([&] { lic::read_purchase_status(200, R"({"data":{}})"); }, "LICENSE_RESPONSE_INVALID"));
    std::string code;
    const std::string d404 = err_detail([&] {
        lic::read_response(p, ks, s, in, 404, R"({"error":{"code":"purchase.unknown","message_key":"license_purchase_unknown","retryable":false}})", nullptr);
    }, code);
    CHECK(code == "LICENSE_SERVER" && gfm::json::parse(d404).get("code")->s == "purchase.unknown");

    // Abholung: Antwort wie bei der Aktivierung, Nachweise an die Nonce gebunden
    const JV& gueltig = vcase(doc, "kauf/gueltig");
    const std::string lease = gueltig.get("store")->get("proofs")->get("lease")->s;
    const std::string grant = gueltig.get("store")->get("proofs")->get("grant")->s;
    JV lc;
    lic::peek_claims(lease, lc);
    lic::Request rs = s;
    rs.nonce = lic::claim_string(lc, "request_nonce");
    const std::string act = lic::claim_string(lc, "activation_id");
    const std::string body = gfm::json::object({{"data", gfm::json::object({{"activation_id", gfm::json::quote(act)},
        {"installation_token", "\"sat_TESTTOKEN_0123456789abcdef\""}, {"url_key", gfm::json::quote(lic::base64url_encode(std::string(32, 'u')))},
        {"service_lease_jws", gfm::json::quote(lease)}, {"version_grant_jws", gfm::json::quote(grant)}, {"revocation_notice_jws", "null"},
        {"server_time", "\"2026-01-10T12:00:00Z\""},
        {"purchase", R"({"purchase_id":"pur_0123456789ABCDEFGHJKMNPQRS","status":"claimed","plan_key":"kauf"})"}})}, {"request_id", "\"r\""}});
    ps = lic::read_purchase_status(201, body);
    CHECK(ps.claimed && ps.planKey == "kauf");
    const lic::Outcome out = lic::read_response(p, ks, rs, in, 201, body, nullptr);
    CHECK(out.activationId == act && out.token == "sat_TESTTOKEN_0123456789abcdef" && out.store.get("mode")->s == "single");
    lic::Request rt = rs;
    rt.op = "trial";
    CHECK(lic::read_response(p, ks, rt, in, 201, body, nullptr).activationId == act);
    lic::Request ro = rs;
    ro.op = "offers";
    const std::string d201 = err_detail([&] { lic::read_response(p, ks, ro, in, 201, body, nullptr); }, code);
    CHECK(code == "LICENSE_RESPONSE_INVALID" && gfm::json::parse(d201).get("reason")->s == "status");  // 201 nur bei neuer Aktivierung
    CHECK(throws_code([&] { lic::read_response(p, ks, s, in, 201, body, nullptr); }, "LICENSE_RESPONSE_INVALID"));  // falsche Nonce
}

void test_sales(const JV& doc) {
    const std::string spki = doc.get("keys")->get("test-fm-1")->s;
    const lic::Package p = lic::parse_package(gfm::json::parse(
        "{\"format\":\"gfm-license-integration\",\"version\":1,\"issuer\":" + gfm::json::quote(doc.get("issuer")->s) +
        ",\"audience\":\"schall-filemaker-license-client\",\"product\":" + gfm::json::quote(doc.get("product")->s) +
        ",\"productName\":\"Testlösung\",\"environment\":\"testing\",\"keys\":{\"test-fm-1\":" + gfm::json::quote(spki) + "}}"));
    const lic::KeySet ks = keys_of(*doc.get("keys"));
    test_sales_catalog(doc, p, ks);
    test_sales_basics(doc);
    test_sales_urls(doc, p);
    test_sales_purchases();
    test_sales_protocol(doc, p, ks);
}

// PT12 (M3): mehrere lizenzierte Lösungen je Client – Zuordnung Datei → Lösung, Rückfall, Mehrdeutigkeit
void test_routing() {
    using R = lic::Routing::Result;
    CHECK_EQ(lic::routing_file_name("  Rechnung.FMP12 "), std::string("rechnung"));
    CHECK_EQ(lic::routing_file_name("/Volumes/Daten/gFM_Business.fmp12"), std::string("gfm_business"));
    CHECK_EQ(lic::routing_file_name("C:\\Daten\\Kunden"), std::string("kunden"));
    CHECK_EQ(lic::routing_file_name(".fmp12"), std::string(".fmp12"));
    CHECK_EQ(lic::routing_file_name("Café Übersicht"), std::string("café Übersicht"));  // nur ASCII wird klein
    lic::Routing r;
    std::string key;
    CHECK(r.resolve("Rechnung", key) == R::None);
    r.assign("schall|gfm-business", "gFM_Business", {"Rechnung.fmp12", "Kunden"});
    // Eine Lösung: jede Datei findet sie, auch eine fremde (Rückfall wie vor M3)
    CHECK(r.resolve("RECHNUNG", key) == R::File && key == "schall|gfm-business");
    CHECK(r.resolve("Andere", key) == R::Single && key == "schall|gfm-business");
    // Zweite Lösung: zugeordnete Dateien eindeutig, fremde Datei mehrdeutig
    r.assign("acme|crm", "CRM", {});
    CHECK(r.resolve("crm.fmp12", key) == R::File && key == "acme|crm");
    CHECK(r.resolve("Kunden", key) == R::File && key == "schall|gfm-business");
    CHECK(r.resolve("Andere", key) == R::Ambiguous && key.empty());
    // Erneutes Configure: dieselbe Lösung bleibt einmal gelistet, die Datei wechselt die Lösung (letzter gewinnt)
    r.assign("acme|crm", "CRM", {"Kunden"});
    CHECK(r.keys().size() == 2);
    CHECK(r.resolve("Kunden", key) == R::File && key == "acme|crm");
    CHECK(r.files_of("schall|gfm-business") == (std::vector<std::string>{"gfm_business", "rechnung"}));
    CHECK(r.files_of("acme|crm") == (std::vector<std::string>{"crm", "kunden"}));
    // Leere Namen werden übergangen
    r.assign("acme|crm", "", {"  "});
    CHECK(r.files_of("acme|crm").size() == 2);
}

// PT13 (M3): Signatur der Verwaltung – Abfrage, Ziel, Serveradresse, kanonische Zeichenkette (Vektoren des Servers)
int admin_error(const std::function<void()>& f) {
    try {
        f();
    } catch (const gfm::Error& e) {
        return e.num;
    }
    return 0;
}
void test_manage(const JV& doc) {
    // Abfrage wie ManageSignature::query: + und %XX dekodiert, RFC 3986 neu kodiert, sortiert, leere Teile weg
    CHECK_EQ(lic::manage_query(""), std::string(""));
    CHECK_EQ(lic::manage_query("since=0&limit=50"), std::string("limit=50&since=0"));
    CHECK_EQ(lic::manage_query("q=m%C3%BCller+gmbh&&a"), std::string("a=&q=m%C3%BCller%20gmbh"));
    CHECK_EQ(lic::manage_query("q=%zz%2"), std::string("q=%25zz%252"));
    CHECK_EQ(lic::manage_query("b=2&a=1&b=1"), std::string("a=1&b=1&b=2"));
    // Ziel aus dem Pfad von LicenseAdmin.Call
    auto t1 = lic::manage_target("licenses", nullptr);
    CHECK(t1.path == "/v1/manage/licenses" && t1.query.empty());
    auto t2 = lic::manage_target("/v1/manage/changes?since=12", nullptr);
    CHECK(t2.path == "/v1/manage/changes" && t2.query == "since=12");
    const JV q = gfm::json::parse("{\"q\":\"Müller & Söhne\",\"limit\":20,\"x\":null,\"aktiv\":true}");
    auto t3 = lic::manage_target("/accounts/", &q);
    CHECK_EQ(t3.query, std::string("aktiv=1&limit=20&q=M%C3%BCller%20%26%20S%C3%B6hne"));
    CHECK_EQ(lic::manage_query(t3.query), t3.query);  // gesendete Abfrage ist schon kanonisch
    for (const char* bad : {"/", "", "../admin", "/licenses/../../admin", "/a//b", "/a b", "/a?x#f", "/licenses/%2e%2e"})
        CHECK_EQ(admin_error([&] { lic::manage_target(bad, nullptr); }), 12003);
    const JV dup = gfm::json::parse("{\"since\":\"1\"}");
    CHECK_EQ(admin_error([&] { lic::manage_target("/changes?since=0", &dup); }), 12003);
    // Serveradresse
    CHECK_EQ(lic::manage_server_base(" https://Lizenz.Example.com/kunde/ "), std::string("https://lizenz.example.com/kunde"));
    CHECK_EQ(lic::manage_server_base("http://127.0.0.1:8090"), std::string("http://127.0.0.1:8090"));
    for (const char* bad : {"http://lizenz.example.com", "ftp://a.test", "https://u:p@a.test", "https://a.test/?x=1",
                            "https://a.test/v1/manage", "https://a.test/../x", "lizenz.example.com"})
        CHECK_EQ(admin_error([&] { lic::manage_server_base(bad); }), 12003);
    // Verbindungsnamen, Zufallswerte
    CHECK(lic::is_connection_name("Eigener Server") && lic::is_connection_name("cloud-1.test") && !lic::is_connection_name(" x") &&
          !lic::is_connection_name("") && !lic::is_connection_name(std::string(65, 'a')) && !lic::is_connection_name("a/b"));
    const std::string u = lic::new_uuid_v4();
    CHECK(u.size() == 36 && u[14] == '4' && std::string("89ab").find(u[19]) != std::string::npos && u != lic::new_uuid_v4());
    CHECK(lic::new_manage_nonce().size() == 22 && lic::new_key_id().size() == 32);
    // Kanonische Zeichenkette: Testvektoren des Servers (ManageSignature::canonical)
    const JV* vectors = doc.get("manage");
    CHECK(vectors && vectors->is(JV::Type::Array) && vectors->items.size() >= 3);
    if (vectors)
        for (const JV& v : vectors->items) {
            const std::string got = lic::manage_canonical(v.get("method")->s, v.get("path")->s, v.get("query")->s, v.get("body")->s,
                                                          v.get("timestamp")->integer(0), v.get("nonce")->s, v.get("device")->s);
            CHECK_EQ(got, v.get("canonical")->s);
        }
}

// PT14 (M3): Geräteschlüssel – nur mit GFM_TEST_KEYCHAIN=1 (schreibt in den Schlüsselbund bzw. CNG des Benutzers)
void test_device_key() {
    const char* k = std::getenv("GFM_TEST_KEYCHAIN");
    if (!k || std::string(k) != "1") return;
    const std::string id = lic::new_key_id();
    const std::string point = lic::create_device_key(id, "gFM Core Unit-Test");
    CHECK(point.size() == 65 && point[0] == '\x04');
    CHECK(lic::device_key_exists(id));
    CHECK_EQ(lic::device_public_point(id), point);
    CHECK(!lic::device_key_exportable(id));
    const std::string data = lic::manage_canonical("POST", "/v1/manage/licenses", "", "{}", 1781000000, "bm9uY2Vub25jZW5vbmNl", "01TEST");
    const std::string sig = lic::device_sign(id, data);
    CHECK(!sig.empty());
    CHECK(lic::device_verify(point, data, sig));
    CHECK(!lic::device_verify(point, data + "x", sig));
    CHECK_EQ(admin_error([&] { lic::create_device_key(id, "doppelt"); }), 12004);
    lic::delete_device_key(id);
    CHECK(!lic::device_key_exists(id));
    CHECK_EQ(admin_error([&] { lic::device_sign(id, data); }), 12004);
    lic::delete_device_key(id);  // fehlt: kein Fehler
}

// PT15 (M3): Verbindungsdatei und Fehlerabbildung – keine Schlüsselkennung und kein Geheimnis in der Ausgabe
void test_connections() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("gfm-licenseadmin-test-" + lic::new_key_id());
    const std::string file = (dir / "license-admin" / "connections.json").string();
    CHECK(lic::read_connections(file).empty());
    lic::ManageConnection c;
    c.name = "Eigener Server";
    c.server = "https://lizenz.example";
    c.deviceId = "01JTESTDEVICE0000000000000";
    c.keyId = lic::new_key_id();
    c.deviceName = "Büro-Mac";
    c.environment = "production";
    c.pairedAt = "2026-12-19T10:00:00Z";
    c.clockOffset = -7;
    lic::write_connections(file, {c});
    const auto back = lic::read_connections(file);
    CHECK(back.size() == 1 && back[0].keyId == c.keyId && back[0].clockOffset == -7 && back[0].deviceName == "Büro-Mac");
#if !defined(_WIN32)
    CHECK((fs::status(file).permissions() & fs::perms::others_read) == fs::perms::none);
    CHECK((fs::status(file).permissions() & fs::perms::group_read) == fs::perms::none);
#endif
    const std::string out = lic::connection_json(back[0]);
    CHECK(out.find(c.keyId) == std::string::npos && out.find("keyId") == std::string::npos);
    CHECK(out.find("\"lastUsedAt\":null") != std::string::npos);
    { std::ofstream(file, std::ios::trunc) << "{kaputt"; }
    CHECK_EQ(admin_error([&] { lic::read_connections(file); }), 12010);
    { std::ofstream(file, std::ios::trunc) << "{\"format\":\"anders\",\"connections\":[]}"; }
    CHECK_EQ(admin_error([&] { lic::read_connections(file); }), 12010);
    std::error_code ec;
    fs::remove_all(dir, ec);
    // Fehlernummern liegen im Bereich 12001–12010
    CHECK(gfm::err::LicenseAdminNotPaired.num == 12001 && gfm::err::LicenseAdminStore.num == 12010 && gfm::err::LicenseAmbiguous.num == 11013);
}

}  // namespace licensetest

void test_license() {
    licensetest::test_routing();
    licensetest::test_connections();
    licensetest::test_device_key();
    licensetest::test_base64url();
    const std::string text = licensetest::read_file(licensetest::vectors_path());
    CHECK(!text.empty());
    if (text.empty()) return;
    const gfm::json::Value doc = gfm::json::parse(text);
    CHECK(doc.get("format") && doc.get("format")->s == "gfm-license-vectors");
    CHECK(doc.get("audience") && doc.get("audience")->s == gfm::license::kAudience);
    CHECK(doc.get("clockTolerance") && doc.get("clockTolerance")->integer(0) == gfm::license::kClockTolerance);
    licensetest::test_keys_and_proofs(doc);
    licensetest::test_vectors(doc);
    licensetest::test_protocol(doc);
    licensetest::test_sales(doc);
    licensetest::test_host_and_store();
    licensetest::test_manage(doc);
}
