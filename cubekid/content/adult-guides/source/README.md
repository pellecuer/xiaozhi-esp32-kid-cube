# Fiches adultes : sources

Chaque fiche adulte tient sur une page A4. Elle explique le jeu au parent ou au grand-parent : le but, quoi préparer, quoi observer, quoi dire et ne pas dire, un mode duo, comment prolonger sans écran, et une zone « Notre moment » à remplir si on veut.

- `fiches.json` : les textes de chaque fiche.
- `style.css` : la mise en page (police Inter).
- `build.py` : écrit une page HTML par fiche.
- `render.js` : imprime chaque page en PDF A4 et en PNG avec Chromium (Playwright).

Pour reconstruire les fiches :

```sh
python3 build.py out fiches.json style.css
node render.js "$PWD/out" 2
cp out/<id>.pdf ../<id>.pdf   # puis réduire out/<id>.png à environ 360 px de large dans ../<id>.png
```

Les PDF sont rendus par Chromium et non par WeasyPrint, parce que la mise en page utilise une grille CSS. Le service sert les PDF tels quels.

Règles de contenu : la fiche décrit l'activité, jamais l'enfant ; elle est écrite pour une fille comme pour un garçon ; elle ne contient ni note, ni score, ni chrono. La zone « Notre moment » reste sur papier, à la maison.
