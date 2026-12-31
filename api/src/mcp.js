// The inbox as an MCP server, for apps such as Claude and ChatGPT.
import { json } from './util.js';
import { newsFrom } from './news.js';

const modern = '2026-07-28';
const legacy = ['2025-11-25', '2025-06-18', '2025-03-26'];
const about =
  'EZREAD is an e-paper book reader that sleeps most of the day. Use send_news to leave a short briefing for its owner. ' +
  'The reader picks it up at the time the owner set and shows it on its screen.';

const text = (description) => ({ type: 'string', description });
const tools = [
  {
    name: 'send_news',
    title: 'Send a briefing to EZREAD',
    description:
      'Use this when the owner wants news, a summary or a reminder on their EZREAD e-paper reader. Leaves one briefing in the ' +
      "reader's inbox. Plain text only: links, pictures and emoji are left out. Up to 16 KB; under 350 words reads best. " +
      'Give either sections or text. Sending the same text again changes nothing.',
    inputSchema: {
      type: 'object',
      properties: {
        title: text('Shown large at the top, two to five words'),
        from: text('Who sends it, for example the name of the app'),
        text: text('The text. A line that starts with "# " is a heading, "- " makes a list'),
        sections: {
          type: 'array',
          description: 'Instead of text: the parts, each with a heading',
          items: { type: 'object', properties: { heading: text('One to three words'), text: text('Plain sentences') }, required: ['text'] },
        },
      },
      required: ['title'],
    },
    annotations: { readOnlyHint: false, destructiveHint: false, idempotentHint: true, openWorldHint: false },
  },
  {
    name: 'inbox_status',
    title: 'Look at the EZREAD inbox',
    description: 'How many briefings wait for the EZREAD reader, and when it last picked some up.',
    inputSchema: { type: 'object', properties: {} },
    annotations: { readOnlyHint: true, openWorldHint: false },
  },
];

export async function mcp(request, body, reader, sender) {
  let q;
  try {
    q = JSON.parse(body);
  } catch {
    return failed(400, null, -32700, 'This is not JSON');
  }
  if (!q || typeof q !== 'object' || typeof q.method !== 'string') return failed(400, null, -32600, 'Send one JSON-RPC request at a time');
  if (q.id === undefined || q.id === null) return new Response(null, { status: 202 });  // a notice

  const params = q.params && typeof q.params === 'object' ? q.params : {};
  const header = request.headers.get('MCP-Protocol-Version') || '';
  const meta = params._meta?.['io.modelcontextprotocol/protocolVersion'] || '';
  const isModern = !!meta || (!!header && !legacy.includes(header));
  if (isModern) {
    if ((meta || header) !== modern) return failed(400, q.id, -32022, 'Unsupported protocol version', { supported: [modern, ...legacy] });
    if (header !== meta) return failed(400, q.id, -32020, 'The MCP-Protocol-Version header and _meta must name the same version');
    if (request.headers.get('Mcp-Method') !== q.method) return failed(400, q.id, -32020, 'The Mcp-Method header must name the same method as the body');
    if (q.method === 'tools/call' && request.headers.get('Mcp-Name') !== params.name)
      return failed(400, q.id, -32020, 'The Mcp-Name header must name the same tool as the body');
  }

  const info = { name: 'ezread', title: 'EZREAD', version: '1.0.0' };
  const lasting = isModern ? { ttlMs: 3600000, cacheScope: 'private' } : {};
  const answer = (result) =>
    json({ jsonrpc: '2.0', id: q.id, result: isModern ? { resultType: 'complete', _meta: { 'io.modelcontextprotocol/serverInfo': info }, ...result } : result });

  if (q.method === 'server/discover' && isModern)
    return answer({ supportedVersions: [modern, ...legacy], capabilities: { tools: {} }, instructions: about, ...lasting });
  if (q.method === 'initialize' && !isModern)
    return answer({
      protocolVersion: legacy.includes(params.protocolVersion) ? params.protocolVersion : legacy[0],
      capabilities: { tools: {} },
      serverInfo: info,
      instructions: about,
    });
  if (q.method === 'ping' && !isModern) return answer({});
  if (q.method === 'tools/list') return answer({ tools, ...lasting });
  if (q.method === 'tools/call') {
    const said = (text, isError = false) => answer({ content: [{ type: 'text', text }], isError });
    if (params.name === 'send_news') {
      const { news, error } = newsFrom(params.arguments || {}, sender.name);
      if (error) return said(error + '.', true);
      const r = await reader.put(news);
      if (r.full) return said('This reader already got 20 briefings in the last 24 hours. Try again tomorrow.', true);
      return said(r.again ? 'The same briefing was already sent today, so nothing changed.' : 'It is in the inbox. EZREAD shows it the next time it looks.');
    }
    if (params.name === 'inbox_status') {
      const s = await reader.status();
      return said(`${s.waiting} waiting. The reader last looked ${s.seen ? new Date(s.seen).toISOString().slice(0, 16).replace('T', ' ') + ' UTC' : 'never'}.`);
    }
    return failed(200, q.id, -32602, 'Unknown tool: ' + params.name);
  }
  return failed(isModern ? 404 : 200, q.id, -32601, 'Method not found');
}

function failed(status, id, code, message, data) {
  return json({ jsonrpc: '2.0', id, error: { code, message, ...(data && { data }) } }, status);
}
