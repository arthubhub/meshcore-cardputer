# Cartes hors ligne pour le Cardputer

La carte est **optionnelle** : elle n'existe que dans le firmware `cardputer_adv_standalone_map`.
Sans carte SD ou sans tuiles, ce firmware fonctionne normalement et l'écran Carte affiche un message.

## Packs prêts à l'emploi

Des packs de cartes faits à partir d'OpenStreetMap sont proposés au téléchargement (lien dans le README du projet) :
vues d'ensemble (Amérique du Nord, Europe, Asie, Océanie), États américains, capitales et grandes villes d'Europe,
grandes villes d'Asie et d'Océanie. Chaque pack est un zip :

1. Dézipper un ou plusieurs packs **à la racine** de la carte microSD (FAT32) : ils vont tous dans le même dossier
   `tiles` (accepter de remplacer les fichiers identiques).
2. Le firmware lit tous les packs présents : les niveaux de zoom viennent des dossiers de `tiles`, et une tuile absente
   à un zoom (hors d'une ville téléchargée) est prise dans un pack moins détaillé, agrandie jusqu'à 4 fois.

Un pack « vue d'ensemble » plus les villes où l'on va : c'est l'usage prévu.

## Produire les packs (développeur)

`build_packs.py` produit tous les packs de `packs/catalog.json` (158 packs, environ 42 Go de tuiles et 6 Go zippés) :

```bash
python3 tools/tiles/build_packs.py --estimate                      # tailles, sans rien produire
python3 tools/tiles/build_packs.py --out ~/cartes-cardputer         # tout (reprend là où il s'est arrêté)
python3 tools/tiles/build_packs.py --out ~/cartes-cardputer --only europe,capital-paris
python3 tools/tiles/build_packs.py --out ~/cartes-cardputer --group 4 --jobs 3
```

Il faut Docker et Python 3, rien d'autre. Pour chaque pack : la zone est découpée dans la dernière extraction
Protomaps d'OpenStreetMap (seules les parties utiles sont téléchargées), dessinée par MapLibre Native dans l'image Docker
de `renderer/` (versions épinglées, polices comprises), convertie au format du Cardputer puis zippée ; les fichiers
intermédiaires sont effacés aussitôt, le disque ne garde qu'un pack en cours plus les zips. Compter environ 4 minutes
pour le pack Europe, moins d'une minute par ville, de l'ordre de deux heures pour tout le catalogue sur 4 cœurs.

Le style est celui de Protomaps (« light ») avec plus de contraste pour un petit écran lu dehors, les noms de rues un
zoom plus tôt, et le barème du style décalé d'un niveau (il est fait pour des tuiles de 512 px, celles-ci en font 256).
Les noms écrits en alphabet latin restent locaux ; les autres passent en anglais (`--lang`).

Licences : données © les contributeurs d'OpenStreetMap (ODbL 1.0), style Protomaps (BSD-3), polices Noto (OFL).
L'attribution est dans chaque pack (`tiles/packs/<id>.txt`, `ATTRIBUTION.txt`) et dans le `README.txt` du dossier
produit, à déposer avec les zips.

## Préparer la carte SD soi-même (sur le PC)

1. Installer Python 3 et Pillow : `pip install pillow`
2. Choisir une source de tuiles **qui autorise l'usage hors ligne**. Les serveurs publics
   `tile.openstreetmap.org` l'interdisent pour du téléchargement en masse
   (https://operations.osmfoundation.org/policies/tiles/). Deux possibilités :
   - un fichier `.mbtiles` raster (exporté depuis QGIS, MOBAC…) → option `--mbtiles` ;
   - un fournisseur de tuiles dont les conditions le permettent → option `--url`.
3. Lancer, par exemple pour 10 km autour de Colomiers, zooms 12 à 15 :

```bash
python3 make_tiles.py --center 43.6116 1.3346 --radius-km 10 --zooms 12-15 --mbtiles ma_zone.mbtiles --out carte
```

4. Copier le dossier `carte/tiles` **à la racine** de la carte microSD (formatée en FAT32).
   Avec `--pack NOM`, la zone se décrit dans `tiles/packs/NOM.txt` au lieu de `tiles/info.txt` : elle s'ajoute alors
   aux packs déjà sur la carte au lieu de les remplacer.

Ordres de grandeur : chaque tuile fait 128 Ko (pixels bruts, lisibles sans décodage par le Cardputer).
10 km de rayon en zooms 12 à 15 ≈ 1 000 tuiles ≈ 130 Mo.

Le mode `--synthetic` génère une fausse carte de test, sans téléchargement.
