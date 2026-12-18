# Session bouche · Ceramic Vowel Synth

Enregistre quatre prises par geste pour commencer, soit 16 WAV. Garde le micro à distance constante, légèrement hors axe pour éviter les plosives. Vise des crêtes autour de −12 à −6 dBFS, sans réverbération, compression ni réduction de bruit. Une prise par fichier, mono PCM 24 bits à 48 kHz de préférence. Coupe le silence avant le geste sans rogner l’attaque et fais un fondu très court à la fin.

| Dossier à côté de l’EXE | Geste à enregistrer | Durée indicative | Déclenchement |
|---|---|---|---|
| `foley/lips/` | Lèvres légèrement humides qui se décollent, petit « p » sans voix | 40–150 ms | Chaque nouvelle attaque détachée |
| `foley/tongue/` | Langue qui se détache du palais, claquement court et net | 30–120 ms | Attaque détachée forte, vélocité 95–127 |
| `foley/breath/` | Petit « h » expiré, sans voyelle ni hauteur précise | 80–250 ms | Attaque détachée douce, vélocité 1–94 |
| `foley/release/` | Fermeture de lèvres ou très légère aspiration de fin de syllabe | 60–250 ms | Relâchement de la dernière touche |

Les lèvres se superposent à la langue ou au souffle. Évite donc de doubler le claquement dans les prises de lèvres. Garde des niveaux proches entre variantes d’un même geste. Le legato conserve l’articulation en cours.

Exemple : `foley/lips/lips_01.wav`. Le nom est libre. L’application charge au démarrage jusqu’à 32 WAV par dossier, de 2 secondes maximum chacun, puis alterne les prises. Redémarre après ajout. `FOLEY` affiche le total chargé et `!` le nombre de fichiers refusés. Les dossiers vides restent silencieux. Le traitement granulaire reçoit la voix et les prises ensemble.
