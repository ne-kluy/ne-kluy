import { SCHEMES } from './content.js';
import { h, svg, openWindow, pause, example } from './ui.js';

const ICONS = {
  phone: '<path d="M14 6h20v36H14z"/><path class="ink" d="M18 11h12v20H18zM22 36h4"/>',
  site: '<path d="M5 9h38v30H5z"/><path class="ink" d="M5 17h38M10 13h1M15 13h1M12 24h24M12 30h14"/>',
  chat: '<path d="M5 8h38v24H22l-9 9v-9H5z"/><path class="ink" d="M12 16h24M12 23h15"/>',
  gift: '<path d="M7 18h34v23H7zM5 11h38v8H5z"/><path class="ink" d="M24 11v30M24 11c-9-1-9-8-4-7 3 1 4 7 4 7s1-6 4-7c5-1 5 6-4 7"/>',
  tag: '<path d="M6 7h18l19 19-17 17L6 24z"/><path class="ink" d="M14 14h1M19 24l9 9M24 19l9 9"/>',
  coins: '<path d="M8 28h14v12H8zM18 18h14v22H18zM28 8h13v32H28z"/><path class="ink" d="M8 28h10M18 18h10M31 14h7M31 20h7M31 26h7"/>',
  code: '<path d="M4 12h40v24H4z"/><path class="ink" d="M11 19v10M18 19v10M25 19v10M33 24h5"/>',
  doc: '<path d="M10 4h20l9 9v31H10z"/><path class="ink" d="M30 4v9h9M16 20h16M16 27h16M16 34c4-5 5 4 9-1"/>',
};
export const icon = name => svg(ICONS[name], '0 0 48 48', 'bait');
const HOOK = '<path d="M27 0v36a11 11 0 0 1-22 0V26l9 10"/>';
const FISH = '<path class="f1" d="M0 30 38 6l34 24z"/><path class="f2" d="M0 30l38 22 34-22z"/><path class="f3" d="M72 30 98 10v40z"/><path class="f4" d="M38 6l8 24-8 22z"/><path class="eye" d="M17 27h5"/>';

export function schemeBody(s) {
  return [
    h('h2', {}, s.name), h('p', { class: 'how' }, s.how), example(s.example),
    h('div', { class: 'two' },
      h('section', { class: 'signs' }, h('h3', {}, '3 признака обмана'), h('ul', {}, s.signs.map(x => h('li', {}, x)))),
      h('section', { class: 'steps' }, h('h3', {}, '4 шага: что делать'), h('ol', {}, s.steps.map(x => h('li', {}, x))))),
  ];
}
export function openScheme(s, onclose) { return openWindow(s.name, schemeBody(s), { onclose }); }

export function home() {
  const depth = [150, 250, 90, 300, 190, 110, 280, 170];
  const hooks = SCHEMES.map((s, i) => {
    const b = h('button', { class: 'hook', style: `--deep:${depth[i]}px;--delay:${-i * 0.7}s` },
      h('span', { class: 'line' }), svg(HOOK, '0 0 32 50', 'metal'), h('span', { class: 'tag' }, icon(s.icon), h('span', {}, s.name)));
    b.addEventListener('click', async () => {
      if (b.classList.contains('up')) return;
      b.classList.add('up');
      await pause(430);
      openScheme(s, () => { b.classList.remove('up'); b.focus(); });
    });
    return b;
  });
  const go = () => document.querySelector('.sea').scrollIntoView({ behavior: 'smooth' });
  return h('div', { class: 'home' },
    h('section', { class: 'hero' },
      h('h1', {}, h('span', {}, 'НЕ'), ' ', h('span', {}, 'КЛЮЙ')),
      svg('<path class="shade" d="M96 0v258a58 58 0 0 1-116 0v-50"/><path class="cord" d="M96 0v70"/><circle class="ring" cx="96" cy="80" r="13"/><path class="body" d="M96 94v164a58 58 0 0 1-116 0"/><path class="point" d="M-33 262l6-70 45 54-26-8z"/>', '-50 0 170 340', 'big-hook'),
      h('div', { class: 'hero-text' },
        h('p', { class: 'lead' }, 'Мошенник бросает приманку: страх, выгоду или просьбу друга. Здесь видно, где спрятан крючок.'),
        h('div', { class: 'row' }, h('button', { class: 'button', onclick: go }, 'Посмотреть приманки'), h('a', { class: 'button red', href: '#/chto-delat' }, 'Меня уже обманули'))),
      h('p', { class: 'note' }, 'Торопят? Значит, пора остановиться.')),
    svg('<path d="M0 60V31l46-14 38 17 52-23 61 19 44-13 57 25 71-31 49 18 66-12 52 24 63-20 47 13 70-27 58 24 49-9 62 19 55-24 74 21 48-16 56 20 61-25 59 17 62-10V60z"/>', '0 0 1300 60', 'torn', true),
    h('section', { class: 'sea', 'aria-label': 'Крючки с приманками' },
      h('p', { class: 'sea-hint' }, 'Нажмите на приманку, и крючок поднимется'),
      h('div', { class: 'hooks' }, hooks),
      svg(FISH, '0 0 100 56', 'fish one'), svg(FISH, '0 0 100 56', 'fish two'), svg(FISH, '0 0 100 56', 'fish three')),
    svg('<path d="M0 0v22l58 17 41-19 72 24 55-16 63 21 48-28 71 19 57-11 66 26 49-23 74 15 52-20 61 24 70-13 46 17 68-25 57 20 63-14 51 19 72-22 49 13 57-9V0z"/>', '0 0 1300 60', 'torn under', true),
    h('section', { class: 'rules' },
      h('h2', {}, 'Три правила на любой случай'),
      h('ol', {},
        h('li', {}, h('b', {}, 'Остановитесь'), h('span', {}, 'Срочность придумал мошенник. Возьмите паузу хотя бы на пять минут.')),
        h('li', {}, h('b', {}, 'Проверьте сами'), h('span', {}, 'Наберите номер банка или друга своей рукой, а не по ссылке из сообщения.')),
        h('li', {}, h('b', {}, 'Расскажите'), h('span', {}, 'Близкий человек со стороны часто видит крючок первым.')))));
}
