import { api } from './ui.js';
export const state = { nick: null, scores: {}, total: 0 };
export async function refresh() {
  try { const me = await api('GET', '/me'); Object.assign(state, { nick: me.nick, scores: me.scores || {}, total: me.total || 0 }); }
  catch { Object.assign(state, { nick: null, scores: {}, total: 0 }); }
}
