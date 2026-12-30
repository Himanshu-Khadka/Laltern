// What may be sent to a reader: plain text with a title.

export const longest = 16 * 1024;  // bytes, the most the reader takes

const tidy = (s, max, lines) => {
  s = s.replace(/\r\n?/g, '\n').replace(lines ? /[\u0000-\u0009\u000b-\u001f\u007f]/g : /[\u0000-\u001f\u007f]/g, ' ').trim();
  return [...s].slice(0, max).join('');
};

// From JSON { title, from, text } or { title, from, sections: [{ heading, text }] },
// or from plain text. Gives { news } or { error }.
export function newsFrom(body, sender) {
  let o = body;
  if (typeof body === 'string') {
    if (!body.trim()) return { error: 'The message is empty' };
    if (body.trimStart()[0] === '{') {
      try {
        o = JSON.parse(body);
      } catch {
        return { error: 'The JSON could not be read' };
      }
    } else {
      o = { text: body };
    }
  }
  if (!o || typeof o !== 'object') return { error: 'The message is empty' };
  const news = { title: typeof o.title === 'string' ? tidy(o.title, 90) : '', from: tidy(typeof o.from === 'string' && o.from.trim() ? o.from : sender || '', 40) };
  if (Array.isArray(o.sections) && o.sections.length) {
    news.sections = [];
    for (const s of o.sections.slice(0, 40)) {
      const heading = typeof s?.heading === 'string' ? tidy(s.heading, 60) : '';
      const text = typeof s === 'string' ? tidy(s, longest, true) : typeof s?.text === 'string' ? tidy(s.text, longest, true) : '';
      if (text) news.sections.push({ heading, text });
    }
    if (!news.sections.length) delete news.sections;
  }
  if (!news.sections) {
    news.text = typeof o.text === 'string' ? tidy(o.text, longest, true) : '';
    if (!news.text) return { error: 'There is no text to show. Send "text" or "sections"' };
  }
  if (new TextEncoder().encode(JSON.stringify(news)).length > longest) return { error: 'The message is longer than 16 KB' };
  return { news };
}
