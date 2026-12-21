// gFM Core – Unit-Tests des Moduls AI (Block 13), eingebunden in unit_tests.cpp
// SDK-freier Teil (plugin/src/ai/ai_util.cpp); die Engine prüft engine/ai mit cargo test (Mock-Server).
// Nur synthetische Daten.

namespace aitest {

using gfm::json::Value;
namespace ai = gfm::ai;

std::string png_b64() {
    // 1×1 PNG (Kopf genügt für die Typerkennung)
    return gfm::base64_encode(std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16));
}

void test_messages_and_options() {
    CHECK(ai::messages_value("Hallo").is(Value::Type::String));
    CHECK(ai::messages_value("[{\"role\":\"user\",\"content\":\"x\"}]").is(Value::Type::Array));
    CHECK(ai::messages_value("  {\"role\":\"user\",\"content\":\"x\"}").is(Value::Type::Object));
    CHECK_EQ(ai::messages_value("{kein JSON").s, std::string("{kein JSON"));
    CHECK_EQ(ai::messages_value("[1, 2").s, std::string("[1, 2"));

    ai::check_options(gfm::json::parse(R"({"temperature":0.2,"tools":[],"onDone":"Fertig","full":true,"schema":{}})"));
    CHECK(throws_code([] { ai::check_options(gfm::json::parse(R"({"temprature":0.2})")); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::check_options(gfm::json::parse("[]")); }, "INVALID_PARAMETER"));
    Value req = gfm::json::parse(R"({"temperature":0.2,"full":true,"onDone":"x","file":"f","maxSize":512,"parallel":2})");
    ai::strip_plugin_keys(req);
    CHECK_EQ(gfm::json::serialize(req), std::string(R"({"temperature":0.2})"));
}

void test_script_tools() {
    std::set<std::pair<std::string, std::string>> allowed = {{"Demo", "KI Kunde suchen"}, {"Andere", "Bericht"}};
    auto ok = [&](const std::string& f, const std::string& s) { return allowed.count({f, s}) > 0; };
    Value req = gfm::json::parse(R"({"tools":[
        {"type":"script","name":"kunde_suchen","description":"Kunde","parameters":{"type":"object"},"script":"KI Kunde suchen"},
        {"type":"script","name":"Bericht","file":"Andere"},
        {"type":"function","function":{"name":"rechnen","parameters":{}}}]})");
    const auto map = ai::script_tools(req, "Demo", ok);
    CHECK_EQ(map.size(), size_t(2));
    CHECK_EQ(map.at("kunde_suchen").script, std::string("KI Kunde suchen"));
    CHECK_EQ(map.at("kunde_suchen").file, std::string("Demo"));
    CHECK_EQ(map.at("Bericht").file, std::string("Andere"));
    CHECK_EQ(map.at("Bericht").script, std::string("Bericht"));  // ohne script gilt der Werkzeugname
    const std::string sent = gfm::json::serialize(req);
    CHECK(sent.find("KI Kunde suchen") == std::string::npos);  // Script-Namen gehen nicht an die Engine
    CHECK(sent.find("\"file\"") == std::string::npos);
    CHECK(sent.find("\"type\":\"script\"") != std::string::npos);
    CHECK(sent.find("rechnen") != std::string::npos);

    Value bad = gfm::json::parse(R"({"tools":[{"type":"script","name":"loeschen","script":"Alles löschen"}]})");
    CHECK(throws_code([&] { ai::script_tools(bad, "Demo", ok); }, "AI_SCRIPT_NOT_ALLOWED"));
    Value other = gfm::json::parse(R"({"tools":[{"type":"script","name":"x","script":"KI Kunde suchen","file":"Fremd"}]})");
    CHECK(throws_code([&] { ai::script_tools(other, "Demo", ok); }, "AI_SCRIPT_NOT_ALLOWED"));  // Freigabe gilt je Datei
    Value twice = gfm::json::parse(R"({"tools":[{"type":"script","name":"Bericht","file":"Andere"},{"type":"script","name":"Bericht","file":"Andere"}]})");
    CHECK(throws_code([&] { ai::script_tools(twice, "Demo", ok); }, "INVALID_PARAMETER"));
    Value none = gfm::json::parse(R"({"messages":"x"})");
    CHECK(ai::script_tools(none, "Demo", ok).empty());
    Value notarray = gfm::json::parse(R"({"tools":{"name":"x"}})");
    CHECK(throws_code([&] { ai::script_tools(notarray, "Demo", ok); }, "INVALID_PARAMETER"));

    const auto l = ai::parse_script_list("KI Kunde suchen\r\n  Bericht  \n\n");
    CHECK_EQ(l.size(), size_t(2));
    CHECK(l.count("Bericht") == 1);
    CHECK_EQ(ai::parse_script_list(R"(["A"," B ",""])").size(), size_t(2));
    CHECK(ai::parse_script_list("").empty());
}

void test_images_and_history() {
    CHECK_EQ(ai::image_mime(std::string("\x89PNG\r\n", 6)), std::string("image/png"));
    CHECK_EQ(ai::image_mime(std::string("\xFF\xD8\xFF\xE0", 4)), std::string("image/jpeg"));
    CHECK_EQ(ai::image_mime("GIF89a"), std::string("image/gif"));
    CHECK_EQ(ai::image_mime(std::string("RIFF\0\0\0\0WEBPVP8 ", 16)), std::string("image/webp"));
    CHECK_EQ(ai::image_mime("%PDF-1.7"), std::string());
    std::string mime, data;
    CHECK(ai::parse_data_url("data:image/png;base64,QUJD", mime, data));
    CHECK_EQ(mime + "|" + data, std::string("image/png|QUJD"));
    CHECK(!ai::parse_data_url("data:image/png,QUJD", mime, data));
    CHECK(!ai::parse_data_url("https://example.com/a.png", mime, data));
    CHECK_EQ(gfm::json::serialize(ai::image_part("image/jpeg", "QUJD", 10, 0)),
             std::string(R"({"type":"image","mime":"image/jpeg","data":"QUJD","width":10})"));

    const Value none = gfm::json::parse("{}");
    Value h = ai::add_message("", "user", "Hallo", none);
    CHECK_EQ(gfm::json::serialize(h), std::string(R"([{"role":"user","content":"Hallo"}])"));
    // Ergebnis von AI.Chat mit Werkzeugaufruf als Assistentennachricht übernehmen
    const std::string chat = R"({"text":"","message":{"role":"assistant","content":"","tool_calls":[{"id":"c1","type":"function","function":{"name":"wetter","arguments":"{}"}}]},"finishReason":"tool_calls"})";
    h = ai::add_message(gfm::json::serialize(h), "assistant", chat, none);
    CHECK_EQ(h.items.size(), size_t(2));
    CHECK(gfm::json::serialize(h.items[1]).find("\"tool_calls\"") != std::string::npos);
    h = ai::add_message(gfm::json::serialize(h), "tool", "12 Grad", gfm::json::parse(R"({"toolCallId":"c1","name":"wetter"})"));
    CHECK_EQ(gfm::json::serialize(h.items[2]), std::string(R"({"role":"tool","content":"12 Grad","tool_call_id":"c1","name":"wetter"})"));
    CHECK(throws_code([] { ai::add_message("", "tool", "x", gfm::json::parse("{}")); }, "MISSING_PARAMETER"));
    CHECK(throws_code([] { ai::add_message("", "boss", "x", gfm::json::parse("{}")); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::add_message("{}", "user", "x", gfm::json::parse("{}")); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::add_message("", "user", "x", gfm::json::parse(R"({"bilder":[]})")); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::add_message("", "user", R"({"role":"assistant","content":"x"})", gfm::json::parse("{}")); },
                      "INVALID_PARAMETER"));
    // Text, der wie JSON beginnt, bleibt Text
    CHECK_EQ(ai::add_message("", "user", "{kein JSON}", none).items[0].get("content")->s, std::string("{kein JSON}"));
    // Bilder als Base64, data:-URL und Bildteil (AI.Image) → image_url mit data:-URL
    const std::string b64 = png_b64();
    Value opts = gfm::json::parse(std::string(R"({"images":[")") + b64 + R"(","data:image/jpeg;base64,QUJD",{"type":"image","mime":"image/png","data":"QUJD"}]})");
    h = ai::add_message("", "user", "Was ist das?", opts);
    const Value* c = h.items[0].get("content");
    CHECK(c && c->is(Value::Type::Array) && c->items.size() == 4);
    if (c && c->items.size() == 4) {
        CHECK_EQ(c->items[0].get("type")->s, std::string("text"));
        CHECK_EQ(c->items[1].get("image_url")->get("url")->s, "data:image/png;base64," + b64);
        CHECK_EQ(c->items[2].get("image_url")->get("url")->s, std::string("data:image/jpeg;base64,QUJD"));
        CHECK_EQ(c->items[3].get("image_url")->get("url")->s, std::string("data:image/png;base64,QUJD"));
    }
    CHECK(throws_code([] { ai::add_message("", "user", "x", gfm::json::parse(R"({"images":["JVBERi0xLjc="]})")); }, "IMAGE_NOT_AN_IMAGE"));
}

void test_similarity_and_codes() {
    CHECK(std::fabs(ai::cosine_similarity("[0.6,0.8]", "[0.6,0.8]") - 1.0) < 1e-12);
    CHECK(std::fabs(ai::cosine_similarity("[1,0]", "[0,2]")) < 1e-12);
    CHECK(std::fabs(ai::cosine_similarity("[1,0]", "[-3,0]") + 1.0) < 1e-12);
    CHECK(throws_code([] { ai::cosine_similarity("[1,0]", "[1,0,0]"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::cosine_similarity("[0,0]", "[1,0]"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::cosine_similarity("[\"a\"]", "[1]"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { ai::cosine_similarity("[]", "[]"); }, "INVALID_PARAMETER"));
    // Codes wie in engine/ai/src/proto.rs, Nummern 14xxx (13xxx gehört dem License Manager)
    CHECK_EQ(std::string(gfm::err::AiInvalidRequest.code), std::string("AI_INVALID_REQUEST"));
    CHECK(gfm::err::AiInvalidRequest.num == 14001 && gfm::err::AiLimit.num == 14017 && gfm::err::AiScriptNotAllowed.num == 14018);
    CHECK(gfm::err::AiEngine.num == 14020 && gfm::err::AiInternal.num == 14099);
    // feste Funktionsnummern (gespeicherte Formeln hängen daran)
    CHECK_EQ(gfm::typeahead::number_of("AI.AddMessage"), short(1217));
    CHECK_EQ(gfm::typeahead::number_of("AI.Chat"), short(1220));
    CHECK_EQ(gfm::typeahead::number_of("AI.Wait"), short(1243));
}

}  // namespace aitest

void test_ai() {
    aitest::test_messages_and_options();
    aitest::test_script_tools();
    aitest::test_images_and_history();
    aitest::test_similarity_and_codes();
}
