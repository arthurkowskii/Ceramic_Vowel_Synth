# Tête en céramique — suivi du prototype

Mise à jour : 28 décembre 2026

## Ceramic FX 0.1 — effet à deux yeux

- [x] Nouveau moteur dans `fx/`, indépendant des synthés et de Proto 0.1 (archives). Quatre formants, cinq voyelles, cycle de huit temps avec seize positions, tempo hôte ou 140 BPM par défaut. Trajectoires originales, sans extraction de l’automation des prises d’Arthur.
- [x] Morph déforme le parcours et raccourcit les transitions. Breath ajoute un bruit filtré dont le niveau suit la source. Le sidechain Articulation accentue et ouvre les voyelles.
- [x] `CeramicFXCheck` : dent de scie à 110 Hz, 22,05/44,1/48/96/192 kHz. Sortie finie et bornée, différences mesurées pour mouvement autonome, Morph, Breath et sidechain. Aucune fuite avec source silencieuse. Ces tests portent sur le moteur seul.
- [x] Processeur JUCE : rappel des deux paramètres, entrée mono/stéréo × sidechain désactivé/mono/stéréo, modulation effective par le dernier canal auxiliaire. Interface à deux yeux intégrée. Release et copie installée dans `%LOCALAPPDATA%\Programs\Common\VST3\Ceramic FX.vst3` validées par pluginval 1.0.4 niveau 5. Essai en DAW à faire.
- [ ] Écoute Arthur : Serum seul, puis Model 15 en entrée et Edge en sidechain. Vérifier si Morph est lisible à l’oreille, si le souffle reste lié au timbre et si les accents suivent les frappes sans écraser le mouvement. Comparer à niveau égal aux deux références du 27 décembre. Langue et choix de carte suspendus.

Les listes qui suivent documentent l’ancienne direction.

## Repartir de zéro sur le son — Proto 0.1 (25 décembre 2026)

Arthur n'est pas satisfait du résultat sonore et performatif : absence de rythmes, deux yeux sans jeu musical convaincant pour un set techno, manque de synthèse de mots jouables en mélodie. **Volonté de refactorer le moteur après cette session**, consignée dans `AGENTS.md`. Références ouvertes : la vidéo d'Andrew Huang « Vowel synthesis blew my mind » (14:47, modulation de voyelles, motion recorder synchronisé, Vowel Blender d'UB DSP) et Chimera (score gestuel, une syllabe par note, beatbox articulatoire). Les trois moteurs existants sont laissés intacts ; le prototype est construit à côté dans `proto/`.

- [x] Écrire `proto/engine.h` et `proto/main.cpp` : horloge interne (100–150 BPM) ou MIDI Clock, boucle de 16 pas écrite par le mouvement des yeux, trois mappings (GATE + VOWEL, ALTERNATE, SWAP EYES), pad vocal 2D à cinq voyelles IPA, scheduler de 16 syllabes consonnes + voyelles avançant à chaque Note On y compris en legato, consonnes synthétisées et foley de `foley/`, drone automatique pour la galerie.
- [x] Compiler `Ceramic_Proto.exe` via `build_proto.ps1` : aucune erreur ni avertissement. Rendu hors ligne sur 2 s : drone + yeux RMS 0,0657 / crête 0,4271 ; phrase de 4 notes RMS 0,1012 / crête 0,4556. Lancement confirmé (fenêtre « Ceramic / Proto 0.1 »). **Aucune écoute par Arthur.**
- [ ] Écouter `Ceramic_Proto.exe` : comparer les trois mappings des yeux, une note tenue avec les yeux qui hachent en 1/16, une phrase en mélodie, avec et sans MIDI Clock, et le drone en libre accès.
- [ ] Décider après écoute quelle direction approfondir (boucle rythmique des yeux vs score de mots chantés) avant d'envisager un portage Teensy ou un remplacement des moteurs du VST3.
- [ ] Si la nouvelle direction est retenue, mettre à jour `AGENTS.md` (notamment « Le clavier donne le rythme, le visage donne l'articulation ») et les mappings CC.

**La sculpture d’Alexia est encore en cours de fabrication et n’a pas été cuite.** `references/Tete-300mm.blend` représente une tête de test. Toutes les cotes, positions et marges mesurées dans Blender concernent uniquement ce modèle. L’intégration dans la sculpture réelle reste à vérifier après cuisson.

## À faire maintenant

- [ ] Avec Alexia, prévoir l’accès par le dessous, le passage des câbles et le démontage avant de terminer le façonnage.
- [x] Retenir pour le prototype le Visaton passif et un module ampli séparé dans la cavité. Fiche Visaton vérifiée : deux languettes (+ 5,2 × 0,5 mm ; − 2,8 × 0,5 mm). Le schéma rév. B prévoit déjà la liaison ligne interne.
- [ ] Pour l’essai, [Adafruit 1752](https://www.adafruit.com/product/1752) + Mean Well GST25E12-P1J (12 V, 2,08 A, centre +). Le [MAX9744](https://cdn-shop.adafruit.com/datasheets/MAX9744.pdf) donne typiquement 8 W à 1 % de distorsion sous 8 Ω à 12 V, sous la cible initiale de 10 à 20 W. Vérifier le niveau utile et le bruit avant choix définitif.
- [ ] Prévoir l’Adafruit 1700 pour la liaison ligne, deux fils souples 22 AWG entre R+/R− et le Visaton. Tester l’ampli près du HP (fils de moins de 10 cm si possible), l’accès au volume et les perturbations sur la langue dans les deux positions.
- [ ] Préférence provisoire d’Arthur : [Visaton FR 8, 8 Ω, réf. 2008](https://www.visaton.de/en/products/drivers/fullrange-systems/fr-8-8-ohm), 240 g. Écouter les graves de Bubblegum avant de trancher. Alternative : [FR 10, 8 Ω, réf. 2021](https://www.visaton.de/en/products/drivers/fullrange-systems/fr-10-8-ohm), 380 g. Vérifier les cosses du modèle choisi.
- [ ] Discuter avec Alexia avant cuisson des appuis intérieurs pour un support amovible. Autre piste : coller un support et y visser le HP avec une retenue de sécurité. Tester la tenue du collage sur un échantillon de même finition.
- [ ] Ampli : 1 × [Adafruit MAX9744 ADA-1752 chez Kiwi Electronics](https://www.kiwi-electronics.com/en/stereo-20w-class-d-audio-amplifier-max9744-946), fournisseur retenu. 22,19 € TTC hors port relevés le 23/12/2026.
- [ ] Câblage GoTronic : STERF 48239 entre la sortie ligne droite du Teensy et l’entrée mini-jack de l’ampli (50 cm, vérifier le trajet jusqu’au sommet) ; CC075RN 08786 entre la sortie amplifiée droite et le HP (1 m à recouper, remplace les deux fils séparés). Alimentation alternative GoTronic PCE24-12 : confirmer le centre positif avant achat.
- [ ] Porter BABBLE sur Teensy 4.1. Envoyer le même signal mono sur les deux sorties ligne. Vérifier la latence, les notes répétées, le legato, les yeux et la langue.

## Électronique — CERAMIC_01 rév. B

- [x] Corriger le MIDI IN, séparer VIN et VUSB sur le PCB et réserver l’USB-B à l’alimentation.
- [x] Retirer le MAX98357A. Prévoir LINE OUT L vers J11 puis le jack J6, et LINE OUT R directement vers l’ampli indépendant. Utiliser la masse ligne.
- [x] Vérifier la rév. B dans KiCad : ERC, DRC avec et sans recalcul des zones, concordance schéma/PCB. Aucune erreur signalée par ces contrôles.
- [ ] Avant fabrication, revoir le placement de l’Audio Adapter, les pistes I²S, le découplage et l’accès aux connecteurs avec les câbles branchés. Relancer les contrôles après modification.
- [ ] Avant de brancher le PC avec l’alimentation externe, ouvrir le pont VIN–VUSB **sur le Teensy** et vérifier l’isolation au multimètre.

## Standalone simple BABBLE — 25 décembre 2026

- [x] Construire `Ceramic_Vowel_Synth_Babble.exe` avec `build.ps1` : dessin de l’exe 01, uniquement BABBLE, trois boutons (clic sur le nom pour VOWELS/WORDS/CHEW/WARP, FLESH/CHOKE/MELT/FRACTURE, ELASTIC/GRAIN), Espace pour le grain, seize touches `QZSEDFTGYHUJKOLP`, foley de `foley/`. La direction GLOSSA est abandonnée.
- [x] Vérifier le lancement et les interactions au clavier/souris : 672×427, changements de modes affichés, glissement d’un bouton (64 → 114) et clic droit (retour à 64), note Q (touche rose et mesure audio). Aucune écoute par Arthur.
- [ ] Écouter ce standalone avec Bubblegum et les prises de bouche ; valider les modes par défaut WORDS / FLESH / ELASTIC et l’intérêt de changer les modes au clic.

## Après cuisson — sculpture réelle

- [ ] Relever les dimensions de la bouche, de l’ouverture inférieure et de la cavité. Consigner les cotes et la date ici.
- [ ] Vérifier avec des gabarits l’insertion et le retrait du haut-parleur et du PCB (140 × 95 mm), puis leur cohabitation avec la langue, les yeux, l’ampli et les câbles.
- [ ] Dimensionner les supports amovibles à partir des mesures réelles. Valider le maintien du haut-parleur, les vibrations et l’accès pour maintenance.
- [ ] Avec Alexia, comparer Bubblegum derrière la bouche et au sommet de la tête cuite, HP invisible. Vérifier la retenue du modèle choisi, la visibilité, les résonances, le bruit de fond et la réponse tactile de la langue pendant le jeu. Comparer avec la sortie jack avant de choisir.
