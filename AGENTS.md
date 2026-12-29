# Ceramic Vowel Synth

README en anglais : ton scientifique, distinguer méthodes, mesures, observations d’écoute et hypothèses. Éviter les accroches promotionnelles. Crédit : Alexia Vergès, céramiste diplômée des Arts Décoratifs de Paris.

## Essai parallèle du 29 décembre 2026 : Ceramic Sine 0.1

Arthur veut une resynthèse exclusivement sinusoïdale, isolée du DSP de Follow. VST3 distinct `CeramicSine_VST3` (Csna), sources `sine/`. Référence : Andrew Huang et Undulae, 1:33–3:18, démonstrations de Philip Rubin. Sélecteur Speech 1970s, Spectral, Ceramic, Hybrid et deux yeux Articulation / Harmonicity. Garder Follow 1.4 indépendant. Validation artistique en attente.

## Direction active depuis le 28 décembre 2026 : Ceramic FX

Ceramic Follow 1.9 (Cfsc) : Morph à gauche, sélecteur RIGHT EYE à droite, valeur mémorisée par mode. Arthur préfère Breath mais entend une couche de bruit distincte. Garder Breath comme référence et essayer Breath II (`fx/aspiration.h`), souffle lié à la vibration de la source. Les neuf modes de la 1.8 restent disponibles. Aucun choix physique définitif.

Retour à Ceramic Follow 1.4 le 29 décembre. Arthur préfère pour l’instant Morph et Breath aux trois essais de Decay (1.5–1.7). Garder la voix active en permanence et vérifier le DSP sur le VST3 installé.

Depuis la 1.4, la tête doit donner l’impression de chercher à parler. Dans `fx/diction.h`, la hauteur monophonique relative oriente la voyelle. Attaques, répétitions et changements de note liés déclenchent un geste fini. Ne pas imposer de séquence temporelle. En cas de hauteur incertaine, conserver l’articulation de l’audio et éviter de présenter une note comme certaine.

Visualiser les voyelles dans un espace 2D inspiré de Vowel Blender : antérieures à gauche, postérieures à droite, ouverture vers le bas. Le curseur et sa trace montrent les coordonnées du moteur en lecture seule.

Interface de Ceramic Follow : Arthur veut un outil sobre et fonctionnel. Deux potentiomètres ronds identiques, Morph et Breath en pourcentage, indicateur INPUT discret. Afficher en lecture seule le mélange de voyelles, la réponse des quatre formants, les fréquences, les Q et le drive. Aucun visage, œil illustré ni bouche animée dans ce VST. Les yeux restent les commandes de la sculpture physique.

Après écoute de la 1.0, Arthur veut retrouver la logique physique de la tête dans `Ceramic Follow` (1.4, Cfsc) : une entrée audio, une sortie, deux yeux. Aucun sidechain ni horloge. L’entrée principale commande directement la diction. INPUT affiche l’activité détectée. Préserver la 1.0 et le laboratoire. Cibles `CeramicFollow_VST3` et `CeramicFollowCheck`.

La tête devient un effet audio autonome. « La tête a sa propre manière de parler. Le musicien lui fournit une matière sonore et influence son comportement. » Le mouvement vocal doit déjà être intéressant les mains libres. Arthur a passé un après-midi à explorer Serum → Vowel Blender. Priorité au workflow en VST3, sans contrainte de carte audio. La langue est suspendue. Deux yeux seulement : tester la différence perceptible de diction avec Morph et le caractère soufflé avec Breath. Tester le Model 15 puis l’Edge directement dans l’entrée principale.

Départ à neuf dans `fx/`. Compiler avec `cmake -S . -B build` puis `cmake --build build --config Release --target CeramicFX_VST3 CeramicFXCheck Experimental --parallel 10`. `Ceramic FX 1` (Cfxb) coexiste avec le checkpoint 0.1 `d16686f` (Cfxa). Garder deux paramètres dans l’effet ; les autres expériences de jeu vivent dans `lab/main.cpp`, application indépendante `experimental.exe`. L’étiquette 1.0 indique la version demandée pour l’essai, pas une validation artistique. Les consignes ci-dessous sur BABBLE, LARYNX, CLAY, Proto 0.1, leurs mappings, presets et l’électronique décrivent les archives. Les conserver intactes. Revoir la carte après validation du jeu.

Arthur et Alexia, céramiste, conçoivent ensemble une tête creuse qui chante quand on en joue. Le dépôt et les photos restent privés. Demander l’accord d’Arthur avant toute publication, tout commit ou tout push.

## Reprise du projet

Lire [TODO.md](TODO.md) à chaque reprise. Après chaque avancée, y consigner les vérifications effectuées, les questions ouvertes et les prochaines étapes. Mettre aussi à jour `AGENTS.md` dès qu’Arthur précise une contrainte durable ou qu’une décision de conception change. Ces informations doivent rester accessibles aux autres agents sans dépendre de l’historique de conversation.

**`references/Tete-300mm.blend` représente une tête de test.** Au 22 décembre 2026, Alexia façonne encore la sculpture destinée à l’instrument. Elle n’a pas été cuite. Toujours préciser sur quelle tête une mesure ou un essai a été réalisé. Les marges calculées dans Blender valent uniquement pour le modèle de test. Attendre les mesures après cuisson et un essai physique d’insertion et de retrait avec les câbles avant de valider l’intégration ou de figer les supports.

## Les têtes d’Alexia

| [Émail bleu](references/alexia-bleu.jpg) | [Tête rose](references/alexia-rose.jpg) | [Lapin](references/alexia-lapin.jpg) |
|:---:|:---:|:---:|
| ![Tête bleu nuit aux yeux décalés et aux dents minuscules](references/alexia-bleu.jpg) | ![Tête rose en cours de fabrication, bouche grande ouverte](references/alexia-rose.jpg) | ![Tête aux oreilles de lapin et aux lèvres roses](references/alexia-lapin.jpg) |

Regarder ces trois photos avant de retoucher le visage ou d’imaginer une nouvelle voix. Les yeux semblent regarder dans deux directions, les dents sont toutes petites et la bouche occupe une place démesurée. C’est à la fois drôle et un peu inquiétant. L’illustration interactive doit garder cette asymétrie. Les photos montrent les sculptures qui inspirent l’instrument ; le prototype électronique définitif reste à construire.

## Direction musicale

À terme, on devrait pouvoir reconnaître la tête sur un disque, puis deviner en la voyant jouer pourquoi elle sonne ainsi. Imaginer un musicien qui tient une seule note, ferme la mâchoire en tournant un œil, puis libère la pression d’un coup avec l’autre. Ce geste doit suffire à construire une phrase. Le clavier donne le rythme, le visage donne l’articulation.

Arthur préfère **BABBLE**. Partir de son oscillateur, de ses sous-harmoniques, du bruit et de ses quatre résonateurs. Il aime le côté synthétique et mobile de cette voix. La recherche de réalisme de LARYNX lui a peu plu. Garder LARYNX et CLAY disponibles pour comparer les moteurs et rouvrir les anciennes sessions. Arthur a écarté la direction GLOSSA (0.9–0.10) : le standalone simple doit rester uniquement BABBLE, sans onglets ni autre moteur.

L’œil gauche pilote MOUTH (CC16), le droit FLESH (CC17, également CC1), la langue TONGUE (CC18). Ces noms restent stables pour l’automation. Dans BABBLE, l’œil gauche propose VOWELS, WORDS, CHEW et WARP ; le droit FLESH, CHOKE, MELT et FRACTURE. La langue propose ELASTIC et GRAIN. Pour évaluer un changement, comparer un mouvement lent, un coup rapide et un retour en sens inverse sur une note tenue, puis immobiliser le geste. Préserver la possibilité de retrouver un son à la main.

VOWELS parcourt U → O → A → E → I en continu. En WORDS, chaque Note On avance d’une syllabe, y compris en legato ou sur la même note. Une note tenue prolonge sa voyelle. La position de base de MOUTH sélectionne l’une des 101 séries de cinq pseudo-mots de `phrases.h`. Le LFO déforme la voyelle sans changer de série. Ne jamais imposer le tempo des syllabes.

## Son de référence

[Bubblegum](presets/Bubblegum.ceramic) est le son choisi par Arthur pendant la session du 18 décembre 2026. BABBLE, CHEW + MELT + GRAIN, positions MIDI **99 / 75 / 10**. MOUTH oscille à 0,28 Hz avec 76 % de profondeur, FLESH à 0,09 Hz avec 16 %. Le LFO de TONGUE est coupé. Les points bleus indiquent les positions de base, les valeurs rouges suivent la modulation. Écouter au moins douze secondes pour couvrir le cycle lent.

Le fichier `.ceramic` contient les paramètres sauvegardés par le processeur, y compris les modes et les LFO. Il ne contient ni audio ni phase instantanée. Bubblegum est embarqué via CMake. Enregistrer les variantes sous un autre nom. Le standalone et le VST3 partagent le dossier `%APPDATA%\Ceramic Vowel Synth\Presets` sous Windows.

## Travail dans le dépôt

`plugin.cpp` contient le processeur JUCE, le MIDI, les presets et l’éditeur commun. `voice.h` contient BABBLE, les gestes, les foleys et la langue. `larynx.h` porte aussi le curseur des mots. Préserver `larynx.bin` et son attribution dans [VOCALSET.txt](VOCALSET.txt). `clay.h` contient le modèle physique. `main.cpp` et `build.ps1` construisent le standalone simple BABBLE (`Ceramic_Vowel_Synth_Babble.exe`), calqué sur le dessin de l’exe 01 : trois boutons MOUTH/FLESH/TONGUE, clic sur le nom pour changer de mode, Espace pour ELASTIC/GRAIN et seize touches `QZSEDFTGYHUJKOLP`.

Configurer avec `cmake -S . -B build`, puis compiler avec `cmake --build build --config Release --target Ceramic_VST3 Ceramic_Standalone --parallel 10`. Fermer le standalone avant de remplacer son exécutable. Vérifier le bundle de `build/Ceramic_artefacts/Release/VST3/` avec pluginval au niveau 5, puis vérifier les notes répétées, le rappel des presets et les anciennes sessions. Conserver les identifiants VST3 et les paramètres existants. Si le format d’état évolue, maintenir la lecture des anciens fichiers et tester Bubblegum. Distinguer les mesures de rendu d’une validation à l’oreille par Arthur.

Compiler le standalone simple avec `powershell -ExecutionPolicy Bypass -File build.ps1`. Il charge les WAV de `foley/` et n’utilise que `voice.h` (BABBLE).

## Prochaine écoute et sculpture

Essayer les prises de bouche décrites dans [FOLEY.md](FOLEY.md) avec BABBLE. Comparer à vélocité douce et forte, puis en legato. Chercher ce que le bruit réel des lèvres apporte à l’attaque en laissant la voyelle synthétique tenir la note.

La cible est autonome, jouable avec un clavier MIDI externe, avec un haut-parleur intérieur, deux yeux rotatifs en céramique et une langue expressive. Pour l’instant le PC produit le son et l’AMEN sert de contrôleur MIDI. Son firmware vit dans un autre dépôt.

## Intention de refactor du moteur (25 décembre 2026)

Arthur n'est pas satisfait du résultat sonore et performatif obtenu jusqu'ici : absence de rythmes, deux yeux sans jeu musical convaincant pour un set techno en libre accès comme en live, et manque de synthèse de mots jouables en mélodie. Il souhaite **repartir de zéro et refactorer le moteur** après la session du 25 décembre 2026.

Le point de départ est `proto/engine.h` et `proto/main.cpp` (`Ceramic_Proto.exe` via `build_proto.ps1`) : horloge interne ou MIDI Clock, boucle de 16 pas écrite par le mouvement des yeux, trois mappings des yeux, pad vocal cinq voyelles IPA, phrase de 16 syllabes consonnes + voyelles avançant à chaque Note On, consonnes synthétisées et foley, drone pour la galerie. Les références musicales ouvertes sont la vidéo d'Andrew Huang « Vowel synthesis blew my mind » (Vowel Blender d'UB DSP, motion recorder synchronisé, modulation de voyelles) et Chimera (score gestuel, une syllabe par note).

Rien n'est encore validé à l'oreille par Arthur. Les moteurs BABBLE, LARYNX et CLAY, les identifiants VST3, les paramètres et la lecture des presets `.ceramic` restent intacts et fonctionnels jusqu'à une décision après écoute. La phrase « Le clavier donne le rythme, le visage donne l'articulation » et la répartition MOUTH à gauche / FLESH à droite sont explicitement remises en question.

## Prototype électronique

La [carte CERAMIC_01 rév. B](hardware/CERAMIC_01/CERAMIC_01.kicad_pro) prévoit un Teensy 4.1, un Audio Adapter SGTL5000, deux encodeurs et un FDC1004 pour les trois électrodes de la langue. Le portage de BABBLE reste à faire. Les contrôles électriques KiCad ne suffisent pas à autoriser la fabrication.

Arthur penche pour le Visaton FR 8 de 8 Ω (réf. 2008, 240 g). Le FR 10 de 8 Ω (réf. 2021, 380 g) reste une alternative. Conserver deux positions possibles : derrière la bouche ou caché au sommet de la cavité. Envisager avec Alexia des appuis façonnés dans la céramique ou un support collé sur lequel visser le haut-parleur démontable. Aucun montage n’est validé. Prévoir un câblage et un ampli classe D séparé permettant les deux essais. Arthur et Alexia choisiront après cuisson et écoute. Garder le bloc secteur de l’ampli à l’extérieur et le réglage de volume accessible. Prévoir le même signal mono sur les deux sorties ligne du SGTL5000. La gauche rejoint le jack extérieur J6 via J11 pour l’enregistrement. La droite et la masse ligne rejoignent directement l’entrée de l’ampli.

L’USB-B de la carte sert uniquement à l’alimentation 5 V. La programmation et le MIDI USB passent par le port natif du Teensy. Avant de connecter le PC avec l’alimentation externe, ouvrir le pont VIN–VUSB sur le Teensy et vérifier l’isolation au multimètre.
