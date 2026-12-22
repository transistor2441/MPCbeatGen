# MPCbeatGen

Générateur de rythmes pour MPC autonome, conçu pour [MPCtakt](https://github.com/transistor2441). C'est un **effet d'insert** : le son passe sans être modifié, et les notes sortent par le port MIDI du plugin, **MPCbeatGen**, calées sur le transport de la MPC.

**État : prototype 0.1.** Testé hors MPC (moteur, calage, port MIDI simulé, simulateur du SDK). Pas encore essayé sur la machine.

## Mise en route avec MPCtakt

1. Copier le dossier `transistor2441 - VST - MPCbeatGen` dans `VST2 Plugins`, puis redémarrer la MPC. Il faut MPC OS 3.10.1 ou plus, et Preferences > Enhancements (Beta) : *Enable Enhancements* et *External Plugin Support*.
2. Sur la piste de MPCtakt, ajouter MPCbeatGen en insert. Page SETUP : `Port OK` doit s'afficher.
3. Preferences > MIDI / Sync : activer **Track** pour l'entrée « MPCbeatGen ».
4. Choisir « MPCbeatGen » comme entrée MIDI de la piste de MPCtakt, Monitor activé.
5. Dans MPCtakt, page MAIN, mettre **Follow** sur *Stopped* ou *Locked*. Sinon la page suivrait les notes reçues, que MPCtakt prend pour des pads joués à la main.
6. Lancer la lecture, puis GENERATE.

Les notes par défaut (0 à 15, canal 1) sont celles de MPCtakt avec Base Note = 0. Les pads suivent l'ordre des kits de sa page GEN : 1-2 kick, 3-4 snare, 5-6 basses, 7 open hat, 8 closed hat, etc.

## Pages

| Page | Contenu | Q-Links |
|---|---|---|
| **GEN** | Catégorie, style, GENERATE, UNDO, EXPORT. À gauche, les 7 lignes : le nom choisit la ligne jouée, le bouton à côté la met sur KEEP ou CHANGE. À droite, les 16 pads : instrument et KEEP / CHANGE. | Instruments des 16 pads |
| **PATTERN** | Le motif de la ligne choisie, mesure par mesure, avec la tête de lecture | Réglages de génération et de jeu |
| **PLAY** | Density, Random, Variation, Bars, Swing, Humanize, Section, Change At, Auto Fill, Fill Type ; STYLE KIT, ALL CHANGE, ALL KEEP | Ceux de la page |
| **NOTES / CHANNELS** | Note et canal de chaque pad (appuyer de nouveau sur la touche pour passer de l'un à l'autre) | Notes, ou canaux |
| **SETUP** | Note Map et APPLY MAP, Export As, Advance, état du port | Ceux de la page |

- **GENERATE** ne réécrit que les cases dont le pad **et** la ligne sont sur CHANGE. Changer un instrument n'a d'effet qu'à la génération suivante (sauf *Off*, immédiat).
- **UNDO** remonte jusqu'à 32 générations (jusqu'au chargement du projet).
- **STYLE KIT** remet sur les pads en CHANGE la répartition d'instruments de la catégorie, comme les kits de MPCtakt.
- **Random** à 0 % reste au plus près du style. **Density** et **Random** agissent à la génération ; **Swing**, **Hum Vel**, **Hum Time** et **Vel Level** agissent en direct. Swing sur *Style* prend le swing habituel du style.
- **Section** s'automatise dans la séquence. **Change At** cale le changement (tout de suite, au temps, à la mesure). **Auto Fill** joue un fill à la dernière mesure de chaque groupe de 2, 4, 8 ou 16.

## Les 7 lignes

- **MAIN** : le rythme. **VAR1**, **VAR2** : le même, un peu ou plus nettement changé.
- **BREAK1** : sans le bas, allégé. **BREAK2** : montée avec roulement de caisse claire.
- **FILL1** : fill sur la fin de la mesure. **FILL2** : sur la plus grande partie. Quatre fills différents dans chaque ligne.

VAR, BREAK et FILL partent toujours du MAIN en place.

## Les styles

| Catégorie | Styles |
|---|---|
| Techno | Peak Time, Deep Techno, Dub Techno, Minimal, Acid Techno, Detroit, Hypnotic, Raw Broken |
| House | Classic House, Deep House, Tech House, Afro House, Jackin House, Progressive, Disco House |
| Trance | Uplifting, Psytrance, Goa, Tech Trance, Hard Trance |
| Hard | Hard Techno, Hardtek, Tribe, Hardstyle, Gabber, Acidcore |
| Drum & Bass | Two-Step DnB, Liquid, Jungle, Neurofunk, Halftime, Breakbeat, Big Beat |
| UK Bass | 2-Step Garage, 4x4 Garage, Dubstep, Future Garage, Grime, Footwork |
| Electro | Electro, Electroclash, EBM, Industrial, Synthwave, IDM |
| Hip Hop | Boom Bap, Lo-Fi, Trap, Drill, Phonk |
| Dub & Latin | Dub, Dancehall, Reggaeton, Baile Funk, Amapiano |
| Downtempo | Trip Hop, Chillout, Ambient, Slow Tribal |

Chaque style décrit ses kicks, caisses, claps et hats, plus ses lignes typiques (skank du dub, dembow, log drum amapiano, basse psytrance, tamborzão, stabs garage...). Ces **frappes signature** ne bougent ni avec Random, ni dans VAR1 et VAR2. Tout est dans `src/bg_styles.h`, en texte : `X...X...X...X...`.

## Écrire ses patterns avec

Un plugin ne peut pas écrire dans le séquenceur de la MPC. Deux chemins :

- **EXPORT** écrit 8 fichiers dans `Content/Patterns/001 Style/` du dossier du plugin : un par ligne, et `ALL` qui les enchaîne. *Export As : Grid* cale tout sur la grille ; *Swing* inclut le swing. **Copier ces fichiers ailleurs avant de supprimer le dossier du plugin.**
- **Enregistrer** la piste qui reçoit le port MPCbeatGen. Pour ne pas entendre les notes en double ensuite, couper **MIDI Play** (page PLAY).

## Limites

- MPC autonomes seulement : le port MIDI est un port ALSA. Le jeu MIDI sur MPC Sample n'est pas prévu.
- Mesure à 4 temps, 16 pas par mesure.
- Un effet ne reçoit pas de MIDI : les pads de la MPC ne peuvent pas commander la matrice.
- Le trajet MIDI ajoute un léger retard. **Advance** (0 à 30 ms) envoie les notes plus tôt pour le rattraper, à régler à l'oreille.
- Deux instances : le deuxième port s'appelle « MPCbeatGen 2 ».

## Compiler et tester

Le dépôt se clone dans `plugins/MPCbeatGen` du [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) 1.2.

```
python3 tools/build.py plugins/MPCbeatGen
python3 plugins/MPCbeatGen/make_skin.py      # après un changement d'écran ou de paramètre, puis recompiler
```

Les commandes des tests sont en tête de `tests/engine_test.cpp` et `tests/plugin_test.cpp`.

Licence MIT.
