import { GAMES } from './content.js';
import { h, api, title, toast } from './ui.js';
import { state, refresh } from './state.js';

export function games() {
  return h('div', { class: 'page' }, title('Игры', 'За каждую игру можно получить до 100 очков. Играть можно и без аккаунта, но тогда результат не сохранится.'),
    h('div', { class: 'game-list' }, GAMES.map((g, i) => h('a', { href: '#/igry/' + g.id }, h('span', { class: 'num' }, String(i + 1)), h('b', {}, g.name), h('span', {}, g.text), h('small', {}, g.id in state.scores ? 'Ваш лучший результат: ' + state.scores[g.id] : g.time)))));
}

let stopTimer = () => {};
export const leaveGame = () => stopTimer();

export async function play(id) {
  stopTimer();
  const info = GAMES.find(g => g.id === id);
  if (!info) return games();
  const { round, task } = await api('POST', `/games/${id}/start`);
  const box = h('div', { class: 'game ' + id });
  const send = data => api('POST', `/games/${id}/answer`, { round, ...data });
  const end = async r => {
    stopTimer();
    if (r.saved) await refresh();
    const s = r.score;
    const panel = h('div', { class: 'result', tabindex: -1 }, h('span', { class: 'stamp' }, String(s)), h('div', {},
      h('h2', {}, s >= 90 ? 'Приманка не сработала' : s >= 60 ? 'Хорошая зоркость' : 'Крючки были хитрые'),
      h('p', {}, r.saved ? `Результат сохранён. Лучший: ${r.best}.` : 'Войдите в аккаунт, чтобы сохранять очки.'),
      h('div', { class: 'row' }, h('button', { class: 'button red', onclick: () => dispatchEvent(new Event('hashchange')) }, 'Сыграть ещё'), h('a', { class: 'button', href: '#/igry' }, 'Все игры'))));
    box.prepend(panel);
    panel.focus({ preventScroll: true }); panel.scrollIntoView({ behavior: 'smooth', block: 'center' });
  };
  const safely = async (button, f) => { button.disabled = true; try { await f(); } catch (e) { toast(e.message); button.disabled = false; } };
  ({ hook, talk, address, knot })[id](box, task, send, end, safely);
  return h('div', { class: 'page' }, h('a', { class: 'back', href: '#/igry' }, '← Все игры'), title(info.name, info.text), box);
}

function hook(box, task, send, end, safely) {
  const marks = task.letters.map(() => new Set());
  const letters = task.letters.map((l, i) => {
    const parts = l.parts.map((p, k) => { const b = h('button', { 'aria-pressed': 'false', onclick: () => { const on = !marks[i].has(k); on ? marks[i].add(k) : marks[i].delete(k); b.setAttribute('aria-pressed', on); } }, p); return b; });
    return { parts, el: h('article', { class: 'letter' }, h('p', { class: 'mark' }, 'Пример'), h('h2', {}, l.from), h('div', { class: 'parts' }, parts)) };
  });
  const done = h('button', { class: 'button red', onclick: () => safely(done, async () => {
    const r = await send({ marks: marks.map(s => [...s]) });
    r.result.review.forEach((notes, i) => notes.forEach((n, k) => {
      const b = letters[i].parts[k]; b.disabled = true;
      b.classList.add(n.hook ? (n.marked ? 'right' : 'missed') : (n.marked ? 'wrong' : 'plain'));
      if (n.hook) b.append(h('small', {}, (n.marked ? 'Верно. ' : 'Пропущено. ') + n.why)); else if (n.marked) b.append(h('small', {}, 'Обычная фраза.'));
    }));
    done.remove(); await end(r);
  }) }, 'Проверить');
  box.append(h('p', { class: 'hint' }, 'Нажимайте на подозрительные фразы. За лишние отметки очки уменьшаются.'), ...letters.map(l => l.el), done);
}

function talk(box, task, send, end, safely) {
  const chat = h('div', { class: 'chat', 'aria-live': 'polite' }), replies = h('div', { class: 'replies' });
  const count = h('p', { class: 'hint' });
  const draw = line => {
    count.textContent = `Реплика ${line.step + 1} из ${task.total}`;
    chat.append(h('p', { class: 'them' }, line.says));
    replies.replaceChildren(...line.replies.map((t, i) => { const b = h('button', { onclick: () => {
      const all = [...replies.children]; all.forEach(x => { x.disabled = true; });
      send({ step: line.step, reply: i }).then(async r => {
        const g = r.result.points;
        chat.append(h('p', { class: 'us' }, t), h('p', { class: 'advice ' + (g === 20 ? 'right' : g ? 'half' : 'wrong') }, h('b', {}, `+${g} `), r.result.note));
        if (r.finished) { replies.replaceChildren(); chat.append(h('p', { class: 'ending' }, r.result.ending)); await end(r); }
        else { draw(r.result.line); replies.scrollIntoView({ behavior: 'smooth', block: 'nearest' }); }
      }).catch(e => { toast(e.message); all.forEach(x => { x.disabled = false; }); });
    } }, t); return b; }));
  };
  box.append(h('p', { class: 'mark' }, 'Пример'), h('h2', {}, task.who), count, chat, replies);
  draw(task.line);
}

function address(box, task, send, end, safely) {
  const said = task.items.map(() => null);
  const cards = task.items.map((it, i) => {
    const pair = [false, true].map(fake => h('button', { 'aria-pressed': 'false', onclick: () => { said[i] = fake; pair.forEach((b, k) => b.setAttribute('aria-pressed', Boolean(k) === fake)); done.disabled = said.includes(null); } }, fake ? 'Подделка' : 'Настоящий'));
    return { pair, el: h('article', { class: 'address-card' }, h('h2', {}, it.shop), h('p', {}, 'Настоящий адрес: ', h('code', {}, it.real)), h('p', { class: 'shown' }, 'Вам прислали: ', h('code', {}, it.shown)), h('div', { class: 'pair' }, pair)) };
  });
  const done = h('button', { class: 'button red', disabled: true, onclick: () => safely(done, async () => {
    const r = await send({ fake: said });
    r.result.review.forEach((v, i) => { cards[i].pair.forEach(b => { b.disabled = true; }); cards[i].el.classList.add(v.ok ? 'right' : 'wrong'); cards[i].el.append(h('p', { class: 'why' }, h('b', {}, v.ok ? 'Верно. ' : 'Неверно. '), (v.fake ? 'Это подделка. ' : 'Это настоящий адрес. ') + v.why)); });
    done.remove(); await end(r);
  }) }, 'Проверить');
  box.append(h('p', { class: 'mark' }, 'Пример'), h('p', { class: 'hint' }, 'Все адреса учебные и никуда не ведут. Сравнивайте по буквам.'), h('div', { class: 'address-grid' }, cards.map(c => c.el)), done);
}

function knot(box, task, send, end, safely) {
  const chosen = [];
  const rope = h('div', { class: 'rope', 'aria-live': 'polite' }), clock = h('b', { class: 'clock' }), bar = h('i');
  const start = performance.now();
  let sent = false;
  const words = task.words.map((w, i) => { const b = h('button', { 'aria-pressed': 'false', onclick: () => {
    const at = chosen.indexOf(i);
    if (at >= 0) chosen.splice(at, 1); else if (chosen.length < task.need) chosen.push(i); else return toast('Уже выбрано пять слов. Нажмите на лишнее, чтобы убрать его');
    b.setAttribute('aria-pressed', at < 0); draw();
  } }, w); return b; });
  const draw = () => { rope.replaceChildren(...Array.from({ length: task.need }, (_, k) => h('span', { class: k < chosen.length ? 'word' : '' }, k < chosen.length ? task.words[chosen[k]] : String(k + 1)))); done.disabled = chosen.length !== task.need; };
  const submit = async () => {
    if (sent) return; sent = true; clearInterval(timer);
    try {
      const r = await send({ words: chosen });
      words.forEach(b => { b.disabled = true; });
      r.result.review.forEach(v => { const b = words[task.words.indexOf(v.word)]; b.classList.add(v.ok ? 'right' : 'wrong'); });
      const bad = r.result.review.filter(v => !v.ok);
      box.append(h('div', { class: 'knot-notes' }, r.result.late ? h('p', {}, 'Время вышло. Попробуйте ещё раз, слова будут другими.') : null,
        ...bad.map(v => h('p', {}, h('b', {}, v.word + ': '), v.why)), !bad.length && !r.result.late ? h('p', {}, 'Узел крепкий: пять случайных слов трудно подобрать и легко запомнить.') : null,
        h('p', {}, h('b', {}, 'Этот пароль не используйте: '), 'он учебный. Для себя придумайте другие случайные слова.')));
      done.remove(); await end(r);
    } catch (e) { sent = false; done.disabled = false; toast(e.message); }
  };
  const done = h('button', { class: 'button red', disabled: true, onclick: submit }, 'Затянуть узел');
  const timer = setInterval(() => {
    const left = Math.max(0, task.seconds - (performance.now() - start) / 1000);
    clock.textContent = Math.ceil(left) + ' с'; bar.style.width = left / task.seconds * 100 + '%';
    if (left <= 0) { clearInterval(timer); if (chosen.length === task.need) submit(); else { clock.textContent = 'Время вышло'; setTimeout(submit, 3300); } }
  }, 200);
  stopTimer = () => clearInterval(timer);
  box.append(h('p', { class: 'hint' }, 'Выберите пять случайных слов. Имена, даты и частые пароли узел ослабляют. Свой настоящий пароль здесь вводить не нужно.'), h('div', { class: 'timer' }, clock, h('span', {}, bar)), rope, h('div', { class: 'words' }, words), done);
  draw(); clock.textContent = task.seconds + ' с';
}
