#include "mcp.h"
#include <ArduinoJson.h>
#include <string.h>

static const char kModern[] = "2026-07-28";
static const char* const kLegacy[] = {"2025-11-25", "2025-06-18", "2025-03-26"};
static const char kAbout[] =
    "EZREAD is an e-paper book reader. Use send_news to put a short text on its screen for the owner to read.";

static bool legacy(const std::string& v) {
  for (const char* k : kLegacy)
    if (v == k) return true;
  return false;
}

static McpReply reply(int code, JsonDocument& d) {
  McpReply r;
  r.code = code;
  serializeJson(d, r.body);
  return r;
}

static McpReply failed(int code, JsonVariantConst id, int number, const std::string& text) {
  JsonDocument d;
  d["jsonrpc"] = "2.0";
  if (!id.isNull()) d["id"] = id;
  d["error"]["code"] = number;
  d["error"]["message"] = text;
  if (number == -32022) {
    JsonArray s = d["error"]["data"]["supported"].to<JsonArray>();
    s.add(kModern);
    for (const char* k : kLegacy) s.add(k);
  }
  return reply(code, d);
}

static void textField(JsonObject props, const char* name, const char* about) {
  props[name]["type"] = "string";
  props[name]["description"] = about;
}

static void listTools(JsonArray tools) {
  JsonObject t = tools.add<JsonObject>();
  t["name"] = "send_news";
  t["title"] = "Send a briefing to the reader";
  t["description"] =
      "Shows a short text on the EZREAD e-paper reader and keeps it under News. Plain text only: links, pictures and "
      "emoji are left out. Up to 16 KB; under 350 words reads best. Give either sections or text.";
  JsonObject in = t["inputSchema"].to<JsonObject>();
  in["type"] = "object";
  JsonObject p = in["properties"].to<JsonObject>();
  textField(p, "title", "Shown large at the top, two to five words");
  textField(p, "from", "Who sends it, for example the name of the app");
  textField(p, "text", "The text. A line that starts with \"# \" is a heading, \"- \" makes a list");
  p["sections"]["type"] = "array";
  p["sections"]["description"] = "Instead of text: the parts, each with a heading";
  JsonObject item = p["sections"]["items"].to<JsonObject>();
  item["type"] = "object";
  JsonObject ip = item["properties"].to<JsonObject>();
  textField(ip, "heading", "One to three words");
  textField(ip, "text", "Plain sentences");
  item["required"].add("text");
  in["required"].add("title");
  t["annotations"]["readOnlyHint"] = false;
  t["annotations"]["destructiveHint"] = false;

  t = tools.add<JsonObject>();
  t["name"] = "reader_status";
  t["title"] = "Ask how the reader is doing";
  t["description"] = "Version, battery, number of books and the newest briefing on the EZREAD reader.";
  t["inputSchema"]["type"] = "object";
  t["inputSchema"]["properties"].to<JsonObject>();
  t["annotations"]["readOnlyHint"] = true;
}

McpReply mcpAnswer(const McpRequest& q, const McpTools& tools) {
  JsonDocument in;
  if (deserializeJson(in, q.body)) return failed(400, JsonVariantConst(), -32700, "This is not JSON");
  if (!in.is<JsonObjectConst>() || !in["method"].is<const char*>())
    return failed(400, JsonVariantConst(), -32600, "Send one JSON-RPC request at a time");
  JsonVariantConst id = in["id"], params = in["params"];
  const std::string method = in["method"].as<const char*>();
  if (id.isNull()) {  // a notice such as notifications/initialized
    McpReply r;
    r.code = 202;
    return r;
  }

  const std::string meta = params["_meta"]["io.modelcontextprotocol/protocolVersion"] | "";
  const bool modern = !meta.empty() || (!q.version.empty() && !legacy(q.version));
  const std::string tool = params["name"] | "";
  if (modern) {
    if ((!meta.empty() && meta != kModern) || (meta.empty() && q.version != kModern))
      return failed(400, id, -32022, "Unsupported protocol version");
    if (q.version != meta) return failed(400, id, -32020, "The MCP-Protocol-Version header and _meta must name the same version");
    if (q.method != method) return failed(400, id, -32020, "The Mcp-Method header must name the same method as the body");
    if (method == "tools/call" && q.name != tool)
      return failed(400, id, -32020, "The Mcp-Name header must name the same tool as the body");
  }

  JsonDocument d;
  d["jsonrpc"] = "2.0";
  d["id"] = id;
  JsonObject r = d["result"].to<JsonObject>();
  if (modern) {
    r["resultType"] = "complete";
    JsonObject who = r["_meta"]["io.modelcontextprotocol/serverInfo"].to<JsonObject>();
    who["name"] = "ezread";
    who["version"] = tools.version;
  }
  auto cacheable = [&]() {
    if (!modern) return;
    r["ttlMs"] = 3600000;
    r["cacheScope"] = "private";
  };

  if (method == "server/discover" && modern) {
    JsonArray s = r["supportedVersions"].to<JsonArray>();
    s.add(kModern);
    for (const char* k : kLegacy) s.add(k);
    r["capabilities"]["tools"].to<JsonObject>();
    r["instructions"] = kAbout;
    cacheable();
  } else if (method == "initialize" && !modern) {
    const std::string want = params["protocolVersion"] | "";
    r["protocolVersion"] = legacy(want) ? want : kLegacy[0];
    r["capabilities"]["tools"].to<JsonObject>();
    r["serverInfo"]["name"] = "ezread";
    r["serverInfo"]["version"] = tools.version;
    r["instructions"] = kAbout;
  } else if (method == "ping" && !modern) {
    // An empty result.
  } else if (method == "tools/list") {
    listTools(r["tools"].to<JsonArray>());
    cacheable();
  } else if (method == "tools/call") {
    std::string said;
    bool good = true;
    if (tool == "send_news") {
      std::string news = "{}";
      if (params["arguments"].is<JsonObjectConst>()) {
        news.clear();
        serializeJson(params["arguments"], news);
      }
      good = tools.sendNews(news, said);
    } else if (tool == "reader_status") {
      said = tools.status();
    } else {
      return failed(200, id, -32602, "Unknown tool: " + tool);
    }
    r["content"][0]["type"] = "text";
    r["content"][0]["text"] = said;
    r["isError"] = !good;
  } else {
    return failed(modern ? 404 : 200, id, -32601, "Method not found");
  }
  return reply(200, d);
}
