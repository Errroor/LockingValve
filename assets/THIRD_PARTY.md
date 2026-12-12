# Шрифты и значки интерфейса

Интерфейс реализован в Qt по макету LockingValve в Figma Make:
https://www.figma.com/make/1NCTl8zcTxVbovC7WL3lxX/3D-Visualization-Module-Expansion

В приложение встроены локальные ресурсы, сетевые запросы для их загрузки не нужны.

- Lucide 0.468.0: SVG из https://github.com/lucide-icons/lucide/tree/0.468.0/icons.
  Лицензия ISC с упоминанием исходных частей Feather в `icons/LICENSE`.
  Цвет `currentColor` заменяется при отрисовке значка.
- Manrope: https://github.com/google/fonts/tree/main/ofl/manrope.
  SIL Open Font License 1.1, `fonts/OFL-Manrope.txt`.
- IBM Plex Mono Regular: https://github.com/google/fonts/tree/main/ofl/ibmplexmono.
  SIL Open Font License 1.1, `fonts/OFL-IBMPlexMono.txt`.

Лицензии копируются в папку `licenses` при установке локальной сборки.
3D-схема строится кодом приложения; внешняя CAD-модель не используется.
