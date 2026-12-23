import { h, title } from './ui.js';
import { home } from './home.js';
import { schemes, urgent, help, stories, shield, rating, profile } from './pages.js';
import { games, play, leaveGame } from './games.js';
import { state, refresh } from './state.js';

const PAGES = [
  ['', 'Главная', home], ['obmany', 'Обманы', schemes], ['chto-delat', 'Что делать', urgent], ['igry', 'Игры', id => id ? play(id) : games()],
  ['zashchita', 'Моя защита', shield], ['pomoshch', 'Помощь', help], ['razbor', 'Разбор', stories], ['reyting', 'Рейтинг', rating], ['profil', 'Профиль', profile]];
const main = document.getElementById('main'), menu = document.getElementById('menu'), menuButton = document.querySelector('.menu-button');
let turn = 0, first = true;

function drawMenu(current) {
  menu.replaceChildren(...PAGES.map(([id, name]) => h('a', { href: '#/' + id, 'aria-current': id === current ? 'page' : null }, id === 'profil' && state.nick ? state.nick : name)));
}
function toggleMenu(open) { document.body.classList.toggle('menu-open', open); menuButton.setAttribute('aria-expanded', open); }

async function show() {
  const mine = ++turn;
  leaveGame();
  document.querySelectorAll('dialog').forEach(d => d.querySelector('.close').click());
  const [, id = '', arg] = location.hash.split('/');
  const page = PAGES.find(p => p[0] === id) || PAGES[0];
  toggleMenu(false);
  let content;
  try { content = await page[2](arg); }
  catch (e) { content = h('div', { class: 'page' }, title('Не получилось'), h('p', {}, e.message), h('button', { class: 'button red', onclick: show }, 'Попробовать ещё раз')); }
  if (mine !== turn) return;
  drawMenu(page[0]);
  document.title = page[0] ? `${page[1]}. НЕ КЛЮЙ` : 'НЕ КЛЮЙ: как распознать мошенников';
  const put = () => { main.replaceChildren(content); scrollTo(0, 0); };
  if (document.startViewTransition && !first && !matchMedia('(prefers-reduced-motion: reduce)').matches) {
    const move = document.startViewTransition(put);
    for (const step of [move.ready, move.finished, move.updateCallbackDone]) step.catch(() => {});  // переход прервали: страница уже показана
  } else put();
  if (!first) main.focus({ preventScroll: true });
  first = false;
}

menuButton.addEventListener('click', () => toggleMenu(!document.body.classList.contains('menu-open')));
addEventListener('keydown', e => { if (e.key === 'Escape') toggleMenu(false); });
document.querySelector('.skip').addEventListener('click', e => { e.preventDefault(); main.focus(); });
const size = document.querySelector('.size-button');
const setSize = on => { document.documentElement.classList.toggle('large', on); size.setAttribute('aria-pressed', on); try { localStorage.setItem('large', on ? '1' : ''); } catch { /* память браузера закрыта */ } };
size.addEventListener('click', () => setSize(!document.documentElement.classList.contains('large')));
try { setSize(localStorage.getItem('large') === '1'); } catch { /* обычный размер */ }

addEventListener('hashchange', show);
await refresh();
show();
