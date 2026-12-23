import { SCHEMES, URGENT, HELP, HELP_CHECKED, TASKS, STORIES, GAMES } from './content.js';
import { h, api, toast, openWindow, field, title, formError, pause } from './ui.js';
import { icon, openScheme } from './home.js';
import { state, refresh } from './state.js';

export function schemes() {
  return h('div', { class: 'page' }, title('Обманы', 'Восемь частых схем. В каждой: как действует мошенник, три признака и четыре шага.'),
    h('div', { class: 'scheme-list' }, SCHEMES.map(s => h('button', { onclick: () => openScheme(s) }, icon(s.icon), h('b', {}, s.name), h('span', {}, s.signs[0])))));
}

export function urgent() {
  const box = h('div', { class: 'urgent-steps', 'aria-live': 'polite' });
  const buttons = URGENT.map(u => h('button', { 'aria-pressed': 'false', onclick: () => pick(u) }, u.name));
  function pick(u) {
    buttons.forEach((b, i) => b.setAttribute('aria-pressed', URGENT[i] === u));
    box.replaceChildren(h('h2', {}, u.name), h('p', { class: 'lead' }, u.lead), h('ol', { class: 'path' }, u.steps.map(s => h('li', {}, s))),
      h('div', { class: 'row' }, h('a', { class: 'button red', href: 'tel:102' }, 'Позвонить 102'), h('a', { class: 'button', href: '#/pomoshch' }, 'Все контакты')));
    box.classList.remove('show'); void box.offsetWidth; box.classList.add('show');
  }
  pick(URGENT[0]);
  return h('div', { class: 'page' }, title('Что делать', 'Вы не виноваты: мошенники готовятся и давят на чувства. Выберите, что случилось, и идите по шагам.'),
    h('div', { class: 'choice' }, buttons), box);
}

export function help() {
  return h('div', { class: 'page' }, title('Помощь', 'Куда обратиться в Казахстане.'),
    h('p', { class: 'warning' }, h('b', {}, 'Важно. '), 'Сайт не заменяет полицию, банк и юриста. Если деньги уходят прямо сейчас, звоните в банк и 102.'),
    h('div', { class: 'contacts' }, HELP.map(c => h('article', {},
      h('div', { class: c.call ? 'number' : 'number word' }, c.big), h('h2', {}, c.title), h('p', {}, c.text),
      c.call && h('a', { class: 'button', href: 'tel:' + c.call }, 'Позвонить ' + c.call),
      c.link && h('a', { class: 'button', href: c.link, target: '_blank', rel: 'noopener noreferrer' }, 'Открыть сайт'),
      c.source && h('small', {}, 'Источник: ', h('a', { href: c.url, target: '_blank', rel: 'noopener noreferrer' }, c.source))))),
    h('p', { class: 'checked' }, `Контакты сверены с официальными сайтами ${HELP_CHECKED}.`));
}

export function stories() {
  const show = s => {
    let step = 0;
    const box = h('div', { class: 'slide', 'aria-live': 'polite' });
    const frames = [...s.text.map(t => [h('p', { class: 'say' }, t)]),
      [h('h3', {}, 'Обсудите'), h('ol', {}, s.ask.map(q => h('li', {}, q)))],
      [h('h3', {}, 'Главное'), h('p', { class: 'say' }, s.main)]];
    const back = h('button', { class: 'button', onclick: () => go(-1) }, 'Назад');
    const next = h('button', { class: 'button red', onclick: () => go(1) }, 'Дальше');
    const count = h('span', { class: 'count' });
    const draw = () => {
      box.replaceChildren(...frames[step]); box.classList.remove('show'); void box.offsetWidth; box.classList.add('show');
      back.disabled = step === 0; next.disabled = step === frames.length - 1; count.textContent = `${step + 1} из ${frames.length}`;
    };
    const go = n => { step = Math.min(frames.length - 1, Math.max(0, step + n)); draw(); };
    const full = h('button', { class: 'button', onclick: () => document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen?.().catch(() => toast('Браузер не разрешил полный экран')) }, 'На весь экран');
    const keys = e => { if (e.key === 'ArrowRight') go(1); if (e.key === 'ArrowLeft') go(-1); };
    addEventListener('keydown', keys);
    draw();
    openWindow(s.name, [h('p', { class: 'mark' }, 'Пример'), h('h2', {}, s.name), h('p', { class: 'person' }, s.who), box, h('div', { class: 'row' }, back, next, count, full)],
      { big: true, onclose: () => { removeEventListener('keydown', keys); if (document.fullscreenElement) document.exitFullscreen(); } });
  };
  return h('div', { class: 'page' }, title('Разбор', 'Короткие истории для семьи, класса или коллектива. Читайте по шагам и обсуждайте. Все люди вымышлены.'),
    h('div', { class: 'story-list' }, STORIES.map((s, i) => h('button', { onclick: () => show(s) }, h('span', { class: 'num' }, String(i + 1)), h('b', {}, s.name), h('span', {}, s.who), h('span', { class: 'mark' }, 'Пример')))));
}

function needAccount(text) {
  return h('div', { class: 'empty' }, h('p', {}, text), h('a', { class: 'button red', href: '#/profil' }, 'Войти или создать аккаунт'));
}
const today = () => { const d = new Date(); return new Date(d - d.getTimezoneOffset() * 60000).toISOString().slice(0, 10); };
const nice = d => d.split('-').reverse().join('.');

export async function shield() {
  const page = h('div', { class: 'page' }, title('Моя защита', 'Личный список дел по безопасности. Его видите только вы.'));
  if (!state.nick) { page.append(needAccount('Чтобы список сохранился, нужен аккаунт: только ник и пароль.')); return page; }
  const list = h('ul', { class: 'tasks' }), progress = h('p', { class: 'progress', 'aria-live': 'polite' }), nearest = h('p', { class: 'nearest' });
  const ideas = h('div', { class: 'ideas' });
  const name = h('input', { name: 'title', maxlength: 120, required: true, autocomplete: 'off', placeholder: 'Например: сменить пароль почты' });
  const due = h('input', { name: 'due', type: 'date', min: '2020-01-01', max: '2100-12-31' });
  const form = h('form', { class: 'task-form', onsubmit: e => { e.preventDefault(); add(name.value, due.value); } },
    field('Что сделать', name), field('Срок, если нужен', due), h('button', { class: 'button red' }, 'Добавить'));
  let tasks = [], show = 'all', asked = 0, timer;
  const search = h('input', { type: 'search', maxlength: 120, autocomplete: 'off', placeholder: 'Например: пароль', oninput: () => { clearTimeout(timer); timer = setTimeout(() => load().catch(e => toast(e.message)), 250); } });
  const SHOWS = [['all', 'Все'], ['open', 'Осталось'], ['late', 'Просрочены'], ['done', 'Сделаны']];
  const filters = SHOWS.map(([id]) => h('button', { type: 'button', onclick: () => act(async () => { show = id; }) }));
  const tools = h('div', { class: 'task-tools' }, field('Найти дело', search), h('div', { class: 'choice', role: 'group', 'aria-label': 'Какие дела показать' }, filters));
  const act = async f => { try { await f(); await load(); return true; } catch (e) { toast(e.message); return false; } };
  async function add(t, d) {
    try { await api('POST', '/tasks', { title: t, due: d }); form.reset(); form.querySelector('.error')?.remove(); search.value = ''; show = 'all'; await load(); }
    catch (e) { formError(form, e.message); }
  }
  async function load() {
    const turn = ++asked, text = search.value.trim();
    const found = await api('POST', '/tasks/list', { text, show, today: today() });
    if (turn !== asked) return;  // пока ждали, спросили заново
    const { counts } = found, whole = !text && show === 'all';
    tasks = found.tasks;
    progress.textContent = counts.all ? `Сделано ${counts.done} из ${counts.all}` : 'Список пока пуст. Начните с одного дела.';
    nearest.textContent = found.nearest ? `Ближайший срок: ${nice(found.nearest.due)}, «${found.nearest.title}»` : '';
    tools.hidden = !counts.all;
    filters.forEach((b, i) => { const [id, name] = SHOWS[i]; b.textContent = `${name}: ${counts[id]}`; b.setAttribute('aria-pressed', id === show); });
    ideas.hidden = !whole;
    list.replaceChildren(...tasks.map(t => {
      const late = !t.done && t.due && t.due < today();
      const row = h('li', { class: t.done ? 'done' : '' },
        h('label', {}, h('input', { type: 'checkbox', checked: t.done, onchange: e => act(() => api('PATCH', '/tasks/' + t.id, { done: e.target.checked })) }), h('span', {}, t.title)),
        h('input', { type: 'date', value: t.due, 'aria-label': 'Срок: ' + t.title, class: late ? 'late' : '', onchange: e => act(() => api('PATCH', '/tasks/' + t.id, { due: e.target.value })) }),
        late && h('b', { class: 'late-mark' }, 'Срок прошёл ' + nice(t.due)),
        h('button', { class: 'remove', 'aria-label': 'Удалить: ' + t.title, onclick: async () => { row.classList.add('leaving'); await pause(220); if (!await act(() => api('DELETE', '/tasks/' + t.id))) row.classList.remove('leaving'); } }, 'Удалить'));
      return row;
    }));
    if (!tasks.length && counts.all) list.append(h('li', { class: 'nothing' }, 'Таких дел нет.'));
    if (!whole) return;
    const have = new Set(tasks.map(t => t.title));
    const left = TASKS.filter(t => !have.has(t));
    ideas.replaceChildren(left.length ? h('h2', {}, 'Готовые дела') : '', ...left.map(t => h('button', { onclick: () => add(t, '') }, '+ ' + t)));
  }
  await load();
  page.append(progress, nearest, tools, list, form, ideas, h('p', { class: 'checked' }, 'Не записывайте сюда пароли, номера карт и документов.'));
  return page;
}

export async function rating() {
  const { rows } = await api('GET', '/rating');
  return h('div', { class: 'page' }, title('Рейтинг', 'Складываются лучшие результаты в четырёх играх. Больше 400 очков набрать нельзя.'),
    rows.length ? h('ol', { class: 'rating' }, rows.map(r => h('li', { class: r.nick === state.nick ? 'me' : '' }, h('span', { class: 'place' }, String(r.place)), h('span', { class: 'who' }, r.nick), h('span', { class: 'bar' }, h('i', { style: `width:${r.total / 4}%` })), h('b', {}, String(r.total)))))
      : h('div', { class: 'empty' }, h('p', {}, 'Пока никто не набрал очков. Можно стать первым.'), h('a', { class: 'button red', href: '#/igry' }, 'Открыть игры')));
}

export async function profile() {
  const page = h('div', { class: 'page' });
  if (!state.nick) {
    let create = false;
    const nick = h('input', { name: 'username', autocomplete: 'username', required: true, maxlength: 16 });
    const pass = h('input', { name: 'password', type: 'password', autocomplete: 'current-password', required: true, maxlength: 100 });
    const eye = h('button', { type: 'button', class: 'link', onclick: () => { const open = pass.type === 'password'; pass.type = open ? 'text' : 'password'; eye.textContent = open ? 'Скрыть пароль' : 'Показать пароль'; } }, 'Показать пароль');
    const send = h('button', { class: 'button red' }, 'Войти');
    const tabs = ['Войти', 'Создать аккаунт'].map((t, i) => h('button', { type: 'button', 'aria-pressed': i === 0 ? 'true' : 'false', onclick: () => {
      create = i === 1; send.textContent = t; pass.autocomplete = create ? 'new-password' : 'current-password'; rules.hidden = !create;
      tabs.forEach((b, k) => b.setAttribute('aria-pressed', k === i)); form.querySelector('.error')?.remove();
    } }, t));
    const rules = h('p', { class: 'hint', hidden: true }, 'Ник: от 3 до 16 знаков, лучше не настоящее имя. Пароль: не меньше 8 знаков, лучше несколько случайных слов. Восстановить пароль нельзя, поэтому запишите его в надёжном месте.');
    const form = h('form', { class: 'login', onsubmit: async e => {
      e.preventDefault(); send.disabled = true;
      try { await api('POST', create ? '/register' : '/login', { nick: nick.value, password: pass.value }); await refresh(); toast(create ? 'Аккаунт создан' : 'Вы вошли'); dispatchEvent(new Event('hashchange')); }
      catch (err) { formError(form, err.message); } finally { send.disabled = false; }
    } }, field('Ник', nick), field('Пароль', pass), eye, rules, send);
    page.append(title('Профиль', 'Нужны только ник и пароль. Телефон, почту и настоящее имя мы не спрашиваем.'), h('div', { class: 'choice small' }, tabs), form);
    return page;
  }
  const remove = () => {
    const pass = h('input', { type: 'password', autocomplete: 'current-password', required: true });
    const form = h('form', { onsubmit: async e => { e.preventDefault(); try { await api('DELETE', '/me', { password: pass.value }); await refresh(); close(); toast('Аккаунт удалён'); location.hash = '#/'; } catch (err) { formError(form, err.message); } } },
      field('Введите пароль, чтобы подтвердить', pass), h('button', { class: 'button red' }, 'Удалить навсегда'));
    const close = openWindow('Удаление аккаунта', [h('h2', {}, 'Удалить аккаунт?'), h('p', {}, 'Исчезнут ник, очки и список дел. Вернуть их будет нельзя.'), form]);
  };
  page.append(title(state.nick, `Всего очков: ${state.total} из 400`),
    h('div', { class: 'score-list' }, GAMES.map(g => h('a', { href: '#/igry/' + g.id }, h('span', {}, g.name), h('b', {}, g.id in state.scores ? String(state.scores[g.id]) : '–')))),
    h('div', { class: 'row' }, h('button', { class: 'button', onclick: async () => { try { await api('POST', '/logout'); await refresh(); toast('Вы вышли'); dispatchEvent(new Event('hashchange')); } catch (e) { toast(e.message); } } }, 'Выйти'), h('button', { class: 'link', onclick: remove }, 'Удалить аккаунт')));
  return page;
}
