# Changelog Darkbass

## 1.6.1 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.

## 1.6.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.

## 1.5.0 (25 déc. 2026)
- Presets dans un dossier : Load User Preset, Save User Preset et Preset Folder (clic sur la barre de presets ou clic droit) enregistrent et chargent autant de presets que voulu dans le dossier choisi, sous-dossiers compris. Un dossier par pédale, ou un seul pour toutes les pédales.
- Les anciens presets User 1 à 9 sont repris automatiquement dans ce dossier.
- Barre de presets : les flèches ◀ ▶ restent toujours affichées, même pendant un réglage, et parcourent les presets d'usine puis ceux du dossier.
- Le menu des presets s'ouvre centré sur la barre.
- L'écran des presets n'est plus jamais vide : le nom du preset reste affiché, suivi de « * » dès qu'un réglage a changé.
- Taille par défaut de la fenêtre : elle est gardée dans tous les cas (projet rouvert, chaîne ou preset rappelé), et les fenêtres déjà ouvertes la suivent.
- Menus communs avec une majuscule à chaque mot.

## 1.4.0 (23 déc. 2026)
- Nouveau moteur : son plus juste sur tous les réglages.
- Réglages renommés : Level, Drive, Bass, Low Mids, High Mids, Treble, Master, Blend (affichés de 0,000 à 1,000), Grunt, Attack, Low Mid Switch, High Mid Switch, Pedal Bypass, Distortion, Active Cab.
- Nouveaux réglages : Model (B7U / VDU), EQ Mode et EQ « Unlinked », Input Gain, Output Gain, Gate, et section baffles complète (2 baffles avec boomer et tweeter, Level, Tweeter Level, Position, Distance, 8 micros + Custom IR, Phase, Pan, Active). Menu clic droit : Engine et Cab section.
- Inverseurs : la position « Flat » s'appelle désormais « Neutral ».
- Un fichier IR chargé devient le micro « Custom IR » ; les projets d'avant la 1.4 qui avaient une IR la retrouvent sur le baffle 1.
- Latence fixe de 64 échantillons, annoncée au DAW.
- Outil de mesure du plugin compilé (tools/refcheck).

## 1.3.1 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » au lieu de « NINE HANDS | DSP » : REAPER range désormais le plugin dans le dossier « Nine Hands DSP » (il coupait l'ancien nom au « | » et affichait « NINE HANDS »). Les projets existants retrouvent le plugin normalement.

