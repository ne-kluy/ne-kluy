// Общие помощники: создание элементов, запросы, окна, сообщения.
export function h(tag, props = {}, ...children) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props || {})) {
    if (v === undefined || v === null || v === false) continue;
    if (k === 'class') el.className = v;
    else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else if (k === 'style') el.style.cssText = v;
    else el.setAttribute(k, v === true ? '' : v);
  }
  el.append(...children.flat(9).filter(c => c !== null && c !== undefined && c !== false));
  return el;
}
export function svg(markup, box, cls, fill) {
  const t = document.createElement('template');
  t.innerHTML = `<svg viewBox="${box}" class="${cls || ''}" ${fill ? 'preserveAspectRatio="none" ' : ''}aria-hidden="true">${markup}</svg>`;
  return t.content.firstChild;
}
export async function api(method, path, body) {
  const options = { method, headers: {} };
  if (method !== 'GET') { options.headers['Content-Type'] = 'application/json'; options.body = JSON.stringify(body || {}); }
  let res, data;
  try { res = await fetch('/api' + path, options); data = await res.json(); }
  catch { throw new Error('Нет связи с сайтом. Проверьте интернет и попробуйте ещё раз'); }
  if (!res.ok) { const e = new Error(data.error || 'Что-то пошло не так'); e.status = res.status; throw e; }
  return data;
}
export const calm = () => matchMedia('(prefers-reduced-motion: reduce)').matches;
export const pause = ms => new Promise(r => setTimeout(r, calm() ? 0 : ms));

let toastTimer;
export function toast(text) {
  const t = document.getElementById('toast');
  t.textContent = text; t.classList.add('on');
  clearTimeout(toastTimer); toastTimer = setTimeout(() => t.classList.remove('on'), 3500);
}
// Окно раскрывается и складывается. onclose вызывается после закрытия.
export function openWindow(label, content, { big = false, onclose } = {}) {
  const d = h('dialog', { class: big ? 'window big' : 'window', 'aria-label': label });
  const close = async () => {
    if (d.classList.contains('closing')) return;
    d.classList.add('closing');
    await pause(260);
    d.close(); d.remove();
    if (onclose) onclose();
  };
  d.append(h('button', { class: 'close', onclick: close, 'aria-label': 'Закрыть' }, '×'), h('div', { class: 'window-body' }, content));
  d.addEventListener('cancel', e => { e.preventDefault(); close(); });
  d.addEventListener('click', e => { if (e.target === d) close(); });
  document.body.append(d);
  d.showModal();
  d.scrollTop = 0;
  return close;
}
export function field(label, input, hint) {
  return h('label', { class: 'field' }, h('span', {}, label), input, hint && h('small', {}, hint));
}
export const example = text => h('div', { class: 'example' }, h('b', {}, 'Пример'), h('p', {}, text));
export function title(text, lead) { return h('div', { class: 'page-title' }, h('h1', {}, text), lead && h('p', { class: 'lead' }, lead)); }
export function formError(form, text) {
  let p = form.querySelector('.error');
  if (!p) { p = h('p', { class: 'error', role: 'alert' }); form.append(p); }
  p.textContent = text;
}
