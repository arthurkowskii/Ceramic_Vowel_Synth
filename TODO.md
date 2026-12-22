# Tête en céramique — suivi du prototype

Mise à jour : 22 décembre 2026

**La sculpture d’Alexia est encore en cours de fabrication et n’a pas été cuite.** `references/Tete-300mm.blend` représente une tête de test. Toutes les cotes, positions et marges mesurées dans Blender concernent uniquement ce modèle. L’intégration dans la sculpture réelle reste à vérifier après cuisson.

## À faire maintenant

- [ ] Avec Alexia, prévoir l’accès par le dessous, le passage des câbles et le démontage avant de terminer le façonnage.
- [ ] Choisir un ampli mono classe D avec entrée ligne, réglage de volume et alimentation externe basse tension. Cible provisoire : 10 à 20 W sous 8 Ω.
- [ ] Tester sur table le [Visaton FR 10, 8 Ω, réf. 2021](https://www.visaton.de/en/products/drivers/fullrange-systems/fr-10-8-ohm), candidat de 105 × 105 × 47 mm et 380 g. Comparer plusieurs distances derrière la bouche de test avec Bubblegum.
- [ ] Porter BABBLE sur Teensy 4.1. Envoyer le même signal mono sur les deux sorties ligne. Vérifier la latence, les notes répétées, le legato, les yeux et la langue.

## Électronique — CERAMIC_01 rév. B

- [x] Corriger le MIDI IN, séparer VIN et VUSB sur le PCB et réserver l’USB-B à l’alimentation.
- [x] Retirer le MAX98357A. Prévoir LINE OUT L vers J11 puis le jack J6, et LINE OUT R directement vers l’ampli indépendant. Utiliser la masse ligne.
- [x] Vérifier la rév. B dans KiCad : ERC, DRC avec et sans recalcul des zones, concordance schéma/PCB. Aucune erreur signalée par ces contrôles.
- [ ] Avant fabrication, revoir le placement de l’Audio Adapter, les pistes I²S, le découplage et l’accès aux connecteurs avec les câbles branchés. Relancer les contrôles après modification.
- [ ] Avant de brancher le PC avec l’alimentation externe, ouvrir le pont VIN–VUSB **sur le Teensy** et vérifier l’isolation au multimètre.

## Après cuisson — sculpture réelle

- [ ] Relever les dimensions de la bouche, de l’ouverture inférieure et de la cavité. Consigner les cotes et la date ici.
- [ ] Vérifier avec des gabarits l’insertion et le retrait du haut-parleur et du PCB (140 × 95 mm), puis leur cohabitation avec la langue, les yeux, l’ampli et les câbles.
- [ ] Dimensionner les supports amovibles à partir des mesures réelles. Valider le maintien du haut-parleur, les vibrations et l’accès pour maintenance.
- [ ] Écouter Bubblegum dans la tête cuite et comparer avec la sortie jack. Vérifier les résonances, le bruit de fond et la réponse tactile de la langue pendant le jeu.
