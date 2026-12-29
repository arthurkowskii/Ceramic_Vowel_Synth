# Tête en céramique — suivi du prototype

Mise à jour : 29 décembre 2026

## Présentation du projet

- [x] README scientifique en anglais : rôles des yeux vérifiés dans `fx/diction.h` et `sine/engine.h`, mesure sur voyelle synthétique distinguée des évaluations perceptives à venir.

- [x] Galerie du README remplacée par une photo des deux têtes au format 16:9. Les trois photos originales restent dans `references/`.
- [ ] Ajouter une photo de la tête de l’instrument après cuisson, quand elle sera disponible.

## Ceramic Follow 1.9 — Breath II

- [x] Sélecteur de la 1.8 rétabli, Breath II ajouté en dernier. Sauvegarde 1.8 : `build/previous-follow-lxa690sa/`. Ceramic Sine reste indépendant.
- [x] CeramicFollowCheck : pulsation du souffle à 110 Hz avec hauteur reconnue et contrôle sans hauteur sur cinq fréquences. Pluginval 5 sur copie installée. `build/probe/breath_compare.py build/previous-follow-lxa690sa` : rappel des neuf modes et rendu identique sur extrait Serum, silence et blocs 128/511 vérifiés. Écart RMS Breath/Breath II ≤ 0,66 dB sur quatre rendus et cinq positions.
- [ ] Comparer à l’oreille dans REAPER après redémarrage. Vérifier les automations normalisées du sélecteur passé de neuf à dix positions.

## Ceramic Sine 0.1 — essai indépendant

- [x] VST3 installé séparément. Speech 1970s : analyse LPC et jusqu’à trois sinus. Spectral : suivi de 16 partiels au maximum. Ceramic : gestes synthétiques selon hauteur, niveau et brillance. Hybrid ajoute la fondamentale détectée. Articulation 50 %, Harmonicity 0 % par défaut.
- [x] Release, comparaison des fichiers installés et pluginval 5 réussis. `build/probe/sine.py installed` : contrôles actifs, blocs 128/511 identiques sur voyelle de test, retour au silence, changements rapides de 22,05 à 192 kHz. Speech : 530/1502/2602 Hz sur cibles 500/1500/2600. Essai mono sur voix naturelles S1/S9 de Rubin : sorties finies et non silencieuses. Huit rendus Serum 2 et Current dans `build/listening/sine/` hors Git.
- [ ] Écouter l’intelligibilité sur voix parlée, la stabilité des partiels et la réponse aux basses et arpèges. Comparer Ceramic et Hybrid sur la même piste. Mesurer la réactivité en jeu ; analyse toutes les 10 ms, sans compensation de latence. Aucun enregistrement vocal embarqué.

## Retour à Ceramic Follow 1.4

- [x] Arthur écarte Decay pour l’instant. Bundle 1.4 original restauré, paramètres Morph et Breath (12 % par défaut) vérifiés, pluginval 5 réussi. Sources recompilées et CeramicFollowCheck réussi. Sauvegarde 1.7 dans `build/previous-follow-tjt1c5yq/`.
- [ ] REAPER avait chargé la 1.7 pendant le remplacement ; redémarrer pour retrouver Breath.

## Ceramic Follow 1.7 — accent de timbre

- [x] Suppression du mélange dry/wet. Accent Q ×2,25 et drive ×4, montée 1,5 ms puis décroissance quadratique de 15 à 1 600 ms. Jauge ACCENT. Test des durées et de 16 répétitions réussi. Sur le VST3 installé, cinq réglages donnent des attaques différentes et la même tenue traitée à 3 s. Pluginval 5 réussi. Sauvegarde 1.6 : `build/previous-follow-iqpan8j4/`.
- [ ] Juger à l’oreille la force de l’accent sur basse et arpégiateur.

## Ceramic Follow 1.6 — enveloppe de l’effet

- [x] Decay ramène le signal à l’entrée originale, module ouverture, mouvement et résonance. VOICE affiche la proportion traitée. L’excitation soufflée est indépendante de Decay avant mélange.
- [x] Après une première compilation périmée malgré le test interne, recompilation de plugin.cpp et vérification directe du VST3 installé via `build/probe/drycheck.py installed` : derniers échantillons différents à 48 kHz 719/2879/8638/23999 puis maintien sur 2 s. Pluginval 5 et CeramicFollowCheck réussis. Sauvegarde 1.5 : `build/previous-follow-jxo3sgyr/`.
- [ ] Comparer sur l’arpégiateur réel avec HOLD. Toujours contrôler la copie installée après compilation.

## Ceramic Follow 1.5 — essai Morph / Decay

- [x] Decay agit sur la durée du geste, la fermeture, les consonnes, le lissage et la résonance. Souffle interne, grave conservé. Nouvel ID `decay`. Rappel testé d’un état 1.4 : Morph conservé, Decay à 42 %, automation Breath non transférée.
- [x] Seize attaques sur seize en doubles croches synthétiques à 140 BPM sur cinq fréquences, rendus Serum 2 et sinus 55 Hz, pluginval niveau 5 sur copie installée. Version 1.4 sauvegardée dans `build/previous-follow-8vbp8ooc/`.
- [ ] Comparer à l’oreille 15 %, 42 % et 85 % sur l’arpégiateur puis en legato.

## Ceramic Follow 1.4 — diction par note

- [x] Avant développement, commit `6a60c93` et tag annoté `ceramic-follow-v1.3.0` poussés et vérifiés sur origin/main. Copie précédente du VST dans `build/previous-follow-r1xf8ort/`.
- [x] Détection de hauteur monophonique inspirée de YIN, attaques indépendantes, relance en legato, inflexion relative, alternance d’articulation, évolution de tenue, occlusion et friction. Carte 2D, note, Hz et témoin ATTACK. Aucun nouveau paramètre ni bus.
- [x] Release installée, pluginval niveau 7 réussi. `CeramicFollowCheck` : 55 Hz tenus, 110 Hz liés et quatre attaques à 220 Hz, six événements sur cinq fréquences de 22,05 à 192 kHz. Huit comparatifs locaux 1.3/1.4 `build/listening/diction/` sur rendus Serum 2 et Current ; sorties identiques par blocs de 128 et 511.
- [ ] Comparer dans REAPER avec les deux exemples d’Arthur. Évaluer les erreurs de note sur accords, basses saturées, vibrato et le suivi de répétitions sans changement d’enveloppe. Les consonnes restent des ébauches acoustiques.

## Ceramic Follow 1.3 — macros et courbe

- [x] Carte 2D des six voyelles avec pondération, curseur et historique de 15 positions à 30 Hz, en parallèle de la courbe. DSP inchangé. Capture de l’éditeur vérifiée, `CeramicFollowCheck` et pluginval niveau 5 sur copie installée réussis. Vérifier la lisibilité du mouvement en jeu dans REAPER.

- [x] Morph : déplacement vocalique continu, ouverture, taille, Q, balance des formants et drive. Breath : excitation bruitée sensible aux attaques, réduction du voisé, élargissement et éclaircissement des résonances. Même identifiant et mêmes paramètres ; le son des anciennes automations évolue.
- [x] Affichage à 30 Hz : pondération des six voyelles, drive avant saturation, fréquences et Q des sections, réponse complexe cumulée de la banque de filtres seule. Capture `build/eyes.png`. Pas de FFT de sortie.
- [x] Comparatifs locaux `build/listening/macros/` : Serum 2, cinq positions espacées de 25 %. Tests mono/stéréo, transport, changements rapides et course Morph sur sources claires et sombres, compilation et pluginval niveau 5 sur copie installée réussis. Ancienne version dans `build/previous-follow-xc_vv25e/`.
- [ ] Écouter en contexte les extrêmes des deux macros et leur combinaison, notamment le grave avec Breath au maximum.

## Ceramic Follow 1.2 — entrée directe

- [x] Interface simplifiée dans `fx/follow_editor.h` : deux potentiomètres ronds, pourcentages, INPUT. Plus de visage. Version installée, capture `build/eyes.png` vérifiée, `CeramicFollowCheck` et pluginval niveau 5 réussis. Moteur inchangé. Ancienne interface sauvegardée dans `build/previous-follow-i8qvwfwu/`.

- [x] Remplacement de la 1.1 en conservant Cfsc, Morph et Breath. Un bus d’entrée et un de sortie mono ou stéréo, sans sidechain. INPUT suit l’activité de l’entrée principale. Copie précédente dans `build/previous-follow-ehowr4j2/`.
- [x] `CeramicFollowCheck` : bus auxiliaires refusés, routage, état, transport, analyse et éditeur validés. Capture vérifiée, fichiers installés comparés au build et pluginval niveau 5 réussi. Vérifier la détection après rescan dans REAPER.

## Ceramic Follow 1.1 — essai après écoute de la 1.0

- [x] VST3 installé séparément. Énergie aiguë relative → voyelle, attaque et amplitude → ouverture, Morph → décalage sombre/clair. Sidechain optionnel. Pas de séquence ni de tempo dans Follow.
- [x] `CeramicFollowCheck` : attaque, tenue, relâchement, brillance sur cinq fréquences d’échantillonnage, routage, éditeur, état et indépendance au transport (différence nulle en changeant BPM et position). Pluginval niveau 5 sur copie installée. Rendus Serum 2 et Current dans `build/listening/follow/`.
- [ ] Comparer dans REAPER sur une même note en faisant varier le filtre du synthé puis les accents. Vérifier si une tenue stable garde assez de vie et si les attaques sont assez distinctes. Décision sur l’horloge ouverte.

## Ceramic Lab — experimental.exe

- [x] Application JUCE autonome dans `lab/main.cpp`, compilation Release et copie à la racine. Aucune entrée micro. Espace lance la boucle, 1–4 déclenchent les gestes, R modifie le motif. Quatre sources internes et import WAV (60 premières secondes, niveau normalisé). L’export recalcule quatre mesures et 850 ms de fin, sans enregistrer le jeu en temps réel.
- [x] Ouverture, capture de la fenêtre et fermeture vérifiées. `experimental.exe --self-test` termine avec code 0 : export et relecture stéréo 48 kHz / 24 bits non silencieux pour chaque source et réimport du premier rendu comme cinquième source. Écriture via fichier temporaire.
- [ ] Valider à l’écoute les gestes, les raccourcis sur clavier physique et le comportement des WAV en boucle. Garder les expériences séparées du VST à deux yeux.

## Ceramic FX 1.0 — à écouter

- [x] VST3 `Ceramic FX 1` installé dans `%LOCALAPPDATA%\Programs\Common\VST3` à côté de la 0.1. Deux yeux, huit voyelles, trois parcours interpolés et subdivisions supplémentaires en fin de course de Morph. Deux filtres par formant, grave séparé, gain de voix adaptatif, souffle plus court et accents de sidechain sensibles aux variations. La bouche affiche les cibles des deux premiers formants.
- [x] Compilation Release, `CeramicFXCheck` (routage, état, ouverture et dessin de l’éditeur, liaison des yeux, mesures DSP), pluginval niveaux 5 et 7 sur copie installée. Test aléatoire sur six fréquences de 22,05 à 192 kHz avec changements brusques, stéréo en opposition et surcharge : sortie finie, bornée et retour au silence.
- [x] Transport simulé : à 137 BPM, départs −0,25 et 7,75 temps et blocs de 127/512 échantillons, différence RMS nulle ; décaler d’un temps ou passer à 115 BPM modifie le signal. `build/Release/CeramicFXCheck.exe --snapshot` écrit `build/eyes.png`.
- [x] Même protocole que pour la 0.1 ci-dessous à Morph 48 % : contraste 17,6 dB contre 10,1 dB ; dernier créneau au-dessus de −40 dB à Breath 100 % : 91 ms contre 319 ms. Mesure ponctuelle, pas un jugement à l’oreille.
- [x] Rendu des VST3 Serum 2 et Current, initialisation et variantes unisson 7 voix ou pluck 428 ms, quatre notes isolées par timbre. Vingt WAV dans `build/listening/v1/` (hors Git). Sortie identique pour des blocs de 31, 128, 256, 1 024 échantillons aux réglages par défaut sur ces quatre essais.
- [x] Deux WAV `Key_Off` / `Key_On` dans le même dossier : huit secondes, Serum 2 unisson en entrée et impulsions Current en commande, 120 BPM. Rendu direct par `Mouth`, différence RMS 0,148. Aucun signal du Current ajouté au mix.
- [ ] Comparer en DAW la 0.1 et la 1.0 sur les mêmes pistes avec automation, vérifier la synchro aux bouclages, le grave sur façade, la ponctuation du sidechain et l’intérêt des deux gestes à l’oreille. Essai physique Model 15 et Edge à faire.

## Ceramic FX 0.1 — effet à deux yeux

Après le checkpoint `d16686f` : essais locaux des VST3 à 48 kHz via Pedalboard 0.9.26. Scripts dans `build/probe/`, sept WAV dans `build/listening/` (hors Git, perdus si nettoyage de build). Aucun changement du plugin installé.

- Bruit blanc RMS 0,08, fenêtres de 50 ms, 40 bandes de 100 Hz entre 200 et 4 200 Hz. Médiane sur 3 s de l’écart entre gain maximal et gain médian par fenêtre : Ceramic Morph 48 %, Breath 0 % = 10,1 dB ; Vowel Blender Man 2 au centre, Classic, Q 1 = 24,2 dB ; Vowel Changer A à fond = 14 dB. Ceramic bouge, les deux références sont fixes. À Q minimal, Blender descend à 10,3 dB.
- Après coupure du bruit, dernier créneau de 1 ms au-dessus de −40 dB par rapport au RMS avant coupure, Breath 100 % : environ 319 ms sur Ceramic, 111 ms sur Blender (LOWS actif). Essai unique. Tester un souffle plus court et davantage de contraste à deux yeux constants après écoute.
- WAV 12 s à RMS global égal : dent de scie 110 Hz tenue, puis impulsions de cette dent de scie, puis de bruit blanc. Blender : trajectoire XY de test, LOWS actif ; Ceramic : cycle interne. Aucune reconstitution de la session Serum.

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
