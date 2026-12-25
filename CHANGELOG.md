# RingThink - historique des modifications

## 3.5.1 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.

## 3.5.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.

## 3.4.0 (25 déc. 2026)
- Sorties stéréo : effet à gauche et son sec à droite en RM et PITCH-SHIFT ; en UB ou LB seul, la bande choisie à gauche et l'autre bande à droite. Clic droit > Stereo Output > Dual Mono pour traiter les deux côtés à l'identique. Les projets existants s'ouvrent en Dual Mono (même son qu'avant).
- Une entrée mono peut alimenter deux sorties.
- UB et LB remis dans le bon sens (UB donnait la bande basse).
- Pédale d'expression (clic droit > Expression Pedal, ou MIDI Learn) : en RM / UB / LB, Fine tourné à fond à gauche, la pédale règle la fréquence et Coarse la course ; en PITCH-SHIFT, talon = aucun décalage, pointe = décalage réglé par Coarse et Fine. Mouvement sans marches, course de la pédale apprise automatiquement, sens inversé par défaut (Invert Expression).
- Filtre plus raide (36 dB par octave).
- Plus de clic ni de reste d'ancien son quand on réenclenche l'effet.
- Même volume quelle que soit la forme d'onde.
- Fréquence de la porteuse lissée sans marches dans le grave.
- Accordage (PRESET / TUNE maintenu) et suivi du pitch-shift jusqu'à 30 Hz.
- Ligne d'état en unités réelles : Hz, kHz, demi-tons, nom de la forme d'onde, harmonique en UB / LB, « Off ».
- Noms des réglages avec une majuscule à chaque mot ; forme d'onde affichée par son nom dans l'automation du DAW.
- Curseur main sur les touches, l'échelle de presets, le gros bouton et les footswitchs.
- Les 9 presets de la pédale sont rangés dans le dossier « Nine Hands DSP/Ring Think » (les presets existants sont repris).

## 3.3.0 (25 déc. 2026)
- Presets dans un dossier : Load User Preset, Save User Preset et Preset Folder (clic sur la barre de presets ou clic droit) enregistrent et chargent autant de presets que voulu dans le dossier choisi, sous-dossiers compris. Un dossier par pédale, ou un seul pour toutes les pédales.
- Les anciens presets User 1 à 9 sont repris automatiquement dans ce dossier.
- Barre de presets : les flèches ◀ ▶ restent toujours affichées, même pendant un réglage. Elles parcourent les réglages en direct (Live), les positions 1 à 9 puis les presets du dossier.
- Le nom des sons d'usine s'affiche dans la barre.
- Le menu des presets s'ouvre centré sur la barre.
- L'écran des presets n'est plus jamais vide : le nom du preset reste affiché, suivi de « * » dès qu'un réglage a changé.
- Taille par défaut de la fenêtre : elle est gardée dans tous les cas (projet rouvert, chaîne ou preset rappelé), et les fenêtres déjà ouvertes la suivent.
- Potards toujours nets en rotation (plus de flou).
- Menus communs avec une majuscule à chaque mot.

## 3.2.2 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » au lieu de « NINE HANDS | DSP » : REAPER range désormais le plugin dans le dossier « Nine Hands DSP » (il coupait l'ancien nom au « | » et affichait « NINE HANDS »). Les projets existants retrouvent le plugin normalement.

## 3.2.1 (30 nov. 2026)
- Taille de la fenetre : a chaque ouverture d'un projet, d'une chaine ou d'un preset, la fenetre s'ouvre a la taille par defaut choisie (clic droit > Plugin size > Default size). Une taille choisie pour une seule fenetre reste valable jusqu'a la fermeture de REAPER.

