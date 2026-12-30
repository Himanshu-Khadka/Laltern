// A small MCP server, so that AI agents on the home network can use EZREAD as
// a tool: send a briefing, or ask how the reader is doing.
//
// It speaks revision 2026-07-28 and the older ones that start with
// "initialize". Nothing here touches the hardware, so it is tested on a
// computer.
#pragma once
#include <functional>
#include <string>

struct McpRequest {
  std::string body;
  std::string version, method, name;  // the headers MCP-Protocol-Version, Mcp-Method and Mcp-Name
};
struct McpReply {
  int code = 200;
  std::string body;  // empty for a notice, which gets no answer
};
struct McpTools {
  std::string version;  // of the firmware
  // Takes a briefing as JSON. False when it can't be used; said is the answer.
  std::function<bool(const std::string& json, std::string& said)> sendNews;
  std::function<std::string()> status;
};
McpReply mcpAnswer(const McpRequest& q, const McpTools& tools);
