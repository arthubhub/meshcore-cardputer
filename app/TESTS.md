# Tests sur le Cardputer ADV
À faire quand le matériel est disponible. Garder le moniteur série ouvert (115200 bauds) pendant
chaque test et copier **tout** le log dans la session suivante : les lignes `[CPADV]` disent ce
que le firmware a détecté.


> **Langue de l'interface** : le firmware démarre en anglais. Pour passer en français : touche `s`
> (Settings), première ligne « Language / Langue », touche `/`. Les noms d'écrans cités ici sont ceux de
> l'interface en français (*Réglages* = *Settings*, *Mode téléphone* = *Phone mode*).

## Avant tout

- [ ] Antenne LoRa vissée sur le Cap **avant** de brancher le Cardputer (émettre sans antenne abîme la radio).
- [ ] Télécharger les fichiers depuis GitHub : onglet **Actions** du dépôt, dernière exécution
      « Cardputer ADV » réussie, section **Artifacts**.
- [ ] Flasher le fichier `...-merged.bin` à l'adresse `0x0` avec ESPConnect
      (https://thelastoutpostworkshop.github.io/ESPConnect/) ou :
      `esptool.py --chip esp32s3 write_flash 0x0 <fichier>-merged.bin`

## Vérification après la mise à jour MeshCore v1.19.0

- [ ] Flasher `firmware-dual.bin` à `0x0`. Vérifier la ligne `dual-boot image: app0 standalone ...,
      app1 companion ...` et relever les versions affichées.
- [ ] En mode clavier, échanger des messages dans les deux sens avec un autre nœud. Passer en mode
      téléphone, connecter l’appli MeshCore en Bluetooth et refaire l’échange.
- [ ] Revenir au mode clavier avec trois pressions sur Échap. Envoyer le log série complet avec les
      lignes `[CPADV]` et `BEAT`, et indiquer dans quel mode un éventuel échec s’est produit.

## Diagnostic série (tous les firmwares) — à faire en premier

- [ ] Ouvrir le moniteur série **après** avoir allumé : le log de démarrage apparaît quand même
      (`---- [CPADV] boot log replay ----`).
- [ ] Bannière : `==== MeshCore Cardputer ADV - ... ====`, version, `reset reason: power-on`,
      `running from partition 'app0'` (ou `app1` en mode téléphone).
- [ ] Ligne `I2C internal bus (SDA 8, SCL 9): N device(s): 0x18(ES8311 audio) 0x34(TCA8418 keyboard) 0x43(PI4IOE ...)`.
      **Noter la liste exacte.** Si 0x34 manque : le clavier ne peut pas marcher (problème matériel / bus).
- [ ] Une ligne `BEAT` toutes les 10 s.
- [ ] (autonome) Taper `help` + Entrée dans le moniteur : la liste des commandes s'affiche.

## Clavier (autonome) — si des touches ne marchent pas

- [ ] Log au démarrage : `TCA8418 keyboard ready (7x8 matrix ...)`, `INT high (idle)`.
- [ ] Commande `keys on`, puis taper chaque rangée du clavier : une ligne `raw 0x.. key .. down -> r. c. -> KEY ...`
      par appui. **Copier les lignes des touches qui ne font rien ou la mauvaise lettre.**
- [ ] La ligne `BEAT` : `keys ok N ev 0 err INT hi` (N augmente quand on tape ; `err` reste à 0).

## Dispositions du clavier, cyrillique et émojis

Vérifié dans le simulateur (`scenarios/cyrillic.txt`, `cyrillic_fr.txt` et `emoji.txt`, aussi avec `SIM_HW=1`) ;
à confirmer sur un vrai Cardputer :

- [ ] Réglages → Claviers (dernière ligne) : Anglais est toujours actif, Russe est `non` au départ. Entrée sur
      Russe l'active, le code `RU` apparaît dans la barre du haut et la ligne d'aide affiche `Ctrl+Space` ;
      `Ctrl+Space` alterne EN/RU dans le chat, la recherche de contacts et les champs de saisie.
- [ ] Après redémarrage, la disposition active et les dispositions activées sont conservées ; avec un ancien
      fichier de réglages, seul l'anglais est actif (les nouveaux champs gardent leurs valeurs par défaut).
- [ ] Chat : taper `Привет, мир! Ёжик` (Maj comprises), envoyer, recevoir et rouvrir la conversation ; un
      Backspace efface toute une lettre cyrillique et l'écran de saisie affiche les octets restants.
- [ ] Recherche de contacts et `@` : taper `ал` en russe trouve `Алексей` ; les accents français et la casse
      fonctionnent toujours. Basculer en français (Réglages → Language / Langue) et vérifier que les noms et
      l'aide de l'écran Claviers ne sont pas tronqués.
- [ ] Message de canal avec un nom d'expéditeur long (plus de 22 octets, par exemple 12 lettres russes) : le nom
      est coupé proprement, reste affiché sur la bulle et le texte du message est complet.
- [ ] Émojis courants et inconnus : icônes monochromes ou remplacement visible, sans casser les lignes.

À renvoyer : le log série du démarrage et le résultat de chaque case (photo de l'écran Claviers bienvenue).

## GPS (autonome) — dehors, ciel dégagé

- [ ] Log : `GPS listening at 115200 baud` puis `NMEA detected at 115200 baud` en moins de 3 s.
      Si `nothing received at ... baud` en boucle : le module ne parle pas (Cap mal enfoncé ?).
- [ ] `gps raw on` : des lignes `NMEA $GNRMC,...` / `$GNGGA,...` chaque seconde. `gps raw off` pour arrêter.
- [ ] Après 1 à 5 min : `GPS fix 43.xxxxx, 1.xxxxx, N sats` et `clock set from GPS`.

## Double démarrage (`cardputer_adv_dual`)

- [ ] Au démarrage : `dual-boot image: app0 standalone (...), app1 companion (...), running standalone`.
- [ ] Réglages → Mode téléphone affiche `Bluetooth >` ; Entrée, Entrée → le Cardputer redémarre,
      log `restarting into the companion (phone app) firmware`, puis bannière `companion BLE`, `partition 'app1'`.
- [ ] En mode téléphone : log `phone mode: press esc ... 3 times`. L'appli MeshCore trouve l'appareil.
- [ ] En mode téléphone, écran éteint (15 s sans touche) : une touche quelconque le rallume, pas seulement `G0`
      (le comportement d'origine vient de l'UI companion, `UITask.cpp:805` : sans connexion elle se rallume
      seule, avec le téléphone connecté elle reste noire ; nous rallumons par n'importe quelle touche).
- [ ] En mode téléphone, GPS : l'activer dans l'appli (réglages de l'appareil → GPS) ; log `GPS detected` au démarrage.
- [ ] Appuyer 3 fois sur `esc` : `esc 1/3`, `2/3`, `3/3`, « Mode clavier... » à l'écran, retour au firmware autonome.
- [ ] Le nom / la clé publique du nœud sont les mêmes dans les deux modes (même identité).

### Données partagées entre les deux modes (VALIDATION-8)

Première mise à jour depuis une image double v0.7 : la partition de données peut contenir l'ancien format du
mode téléphone. Elle est alors reformatée **une dernière fois** (log `formatting the data partition - its previous
content is LOST`) : faire *Settings › Restore from SD* ensuite. Après ça, plus aucune perte.

- [ ] Mode clavier : log `FS keyboard: data partition mounted (LittleFS, … KB used)`, sans `FORMATTED`.
      Noter la clé (`identity loaded, key xxxxxxxx...`) et le nombre de contacts.
- [ ] Passer en mode téléphone : log `FS companion: data partition mounted (LittleFS, …)`, **pas** de
      `SPIFFS: mount failed`, démarrage en environ 1 s (avant : 34 s), pas de `IdentityStore::save()`.
- [ ] Dans l'appli MeshCore : la clé publique du nœud est la même que celle notée en mode clavier.
- [ ] Revenir (esc ×3) : même clé, mêmes contacts, mêmes conversations, aucun `FORMATTED` ni `Corrupted dir pair`.
- [ ] Refaire l'aller-retour une deuxième fois : toujours rien de perdu.

### Réception radio, même mesure dans les deux modes (VALIDATION-9)

Les deux firmwares affichent maintenant la même partie radio dans la ligne `BEAT` :
`radio rx N err E tx T nf -112 last -95dBm/6.5dB 12s ago | off-rx 0.2% gap 35ms`, et une ligne par paquet
(`rx #N: rssi …`) ou par erreur (`rx error #N: rssi …, snr … (strong signal: suspect the SPI bus | weak signal)`).
MeshCore affiche aussi `readData(-7)` (paquet abîmé en l'air) ou `readData(-705/-707)` (échange SPI raté).

- [ ] Même endroit, 10 minutes en mode clavier puis 10 minutes en mode téléphone, écran éteint : noter
      `rx` et `err` à la fin de chaque période.
- [ ] Mode clavier **sans carte SD** (la retirer avant de démarrer), 10 minutes : noter `rx` et `err`.
- [ ] Copier toutes les lignes `rx error` et `readData(...)` : le signal (rssi/snr) des erreurs dit si c'est la
      radio ou le bus SPI.

## Routeurs proches (RADIO-8)

À faire à un endroit où un routeur est à portée directe (mode clavier, moniteur série ouvert).

- [ ] Accueil → `N` : l'écran « Nearby routers » s'ouvre et affiche `Searching... 15 s`.
      Log : `discover: request sent (zero hop), 0 repeaters known`.
- [ ] Chaque réponse ajoute une ligne, et le log affiche `discover: repeater xxxxxxxx, it heard us at … dB, we heard it at … dB`.
      Les deux SNR de la ligne (aller / retour) sont les mêmes que dans le log.
- [ ] `R` avant 30 s : message « Please wait », aucun nouvel envoi radio. `R` après 30 s : nouvelle recherche, la liste
      est conservée et complétée.
- [ ] `Entrée` sur un routeur connu : sa fiche contact. Sur un routeur inconnu (début de clé) : message expliquant
      que son nom arrivera avec sa prochaine annonce.
- [ ] Aucun routeur à portée : « No router answered » à la fin des 15 s.

## Région et taille d'identifiant (RADIO-9, RADIO-10)

Valeurs par défaut : aucune région, 1 octet. Ce sont les seules qui passent par tous les routeurs. Une fois les
essais finis, revenir à ces valeurs si le réseau local n'utilise ni région ni identifiants longs.

- [ ] Au démarrage, le log affiche `floods: path ID 1 byte(s), region none`. La commande série `flood` donne la même chose.
- [ ] Après une mise à jour : nom, puissance et autres réglages sont conservés.
- [ ] Réglages → *Path ID size* : `/` passe à 2 octets, avec l'avertissement « Repeaters must be 1.14+ ».
- [ ] S'annoncer (Contacts → `A`), puis dans le journal radio : la ligne `>ADV` (`>` = envoyé), `Entrée` : « ID on 2 byte(s) ».
- [ ] Un autre nœud reçoit l'annonce au travers d'un routeur 1.14 ou plus. Refaire avec 3 octets.
- [ ] Réglages → *Region* : taper le nom utilisé localement (ex. `fr`), `Entrée` : bannière, puis la valeur dans la liste.
      La casse compte : `FR` et `fr` sont deux régions. Le log `settings saved (ok)` apparaît.
- [ ] Après redémarrage, le log affiche `floods: path ID … region fr`.
- [ ] S'annoncer : dans le journal, `>ADV` avec `TF` et `=` (flood avec notre région). Un message de canal aussi.
- [ ] **Vérifier le nom de région :** dans le journal, les paquets des voisins avec `TF` et `=` portent notre région ; avec
      `~`, une autre. Si un autre nœud n'entend plus rien, le routeur ne connaît pas ce nom : il lui faut
      `region put <nom>` puis `region allowf <nom>`. Effacer le texte et valider enlève la région.
- [ ] Un nom `$prive` ou `fr eu` est refusé avec un message, la région ne change pas.
- [ ] Message vers un contact sans chemin, avec 2 octets : il arrive, l'accusé revient, et la fiche du contact affiche
      une route en groupes de 4 chiffres, par ex. `a1b2>c3d4`. Le message suivant part en direct.

## Depuis un message vers le profil (MESSAGING-9)

- [ ] Dans une conversation, `Fn+;` encadre le dernier message et l'aide devient « Enter:details ». `Fn+;` recule, `Fn+.` avance.
- [ ] `Entrée` : expéditeur, heure, sauts, SNR, profil. Les valeurs sont celles de la bulle.
- [ ] `Entrée` encore : la fiche du contact, avec sa route. `` ` `` deux fois : retour à la conversation, même message encadré.
- [ ] Taper une lettre quitte la sélection : `Entrée` envoie le message, il n'ouvre pas de détail.
- [ ] Sur son propre message : état, nombre d'essais, destinataire.
- [ ] Message reçu pendant une sélection : le même message reste encadré.
- [ ] Canal, expéditeur connu : « name match » et sa fiche. `M` depuis la fiche, retour : on revient bien au canal.
- [ ] Canal, expéditeur inconnu : message « Channels only give a name ».

## Temps d'émission (RADIO-4)

- [ ] Système → *Transmit, 1 h* : la valeur monte après quelques annonces, avec `/ 10 %` sur les réglages EU.
- [ ] Le log `BEAT` contient `air x.xx%/10%`. Les deux valeurs sont cohérentes.
- [ ] Une heure après le dernier envoi, la valeur est revenue à zéro ou presque.
- Alerte à 8 % puis à 10 % : vérifiée au simulateur. Sur l'appareil, il faudrait émettre plus de 5 minutes en une heure.

## Journal radio (RADIO-6)

- [ ] Réglages → *Packet log* : les paquets s'ajoutent en haut, avec heure, type, expéditeur, route et SNR.
- [ ] Les SNR sont proches de ceux des lignes de réception du log série.
- [ ] Le curseur (`.`) ou `P` affiche « paused » : la liste ne bouge plus et le total continue de monter. `P` repart du plus récent.
- [ ] `Entrée` : le détail du paquet. « Heard via » est l'identifiant du routeur d'où il vient.
- [ ] Avec carte SD, `L` : « SD » dans le titre, log `packet capture on`. Après quelques minutes, `L` à nouveau.
      Sur un PC, `cardputer_packets.csv` a une ligne d'en-tête et une ligne par paquet.
- [ ] Pendant la capture, messages et réception continuent. Comparer le taux d'erreurs du `BEAT` avec et sans capture.
- [ ] Sans carte SD, `L` affiche « No SD card ». `C` vide la liste.

## Zoom de la carte (MAP-6)

Il faut le firmware avec carte et des tuiles sur la SD. Le log de démarrage donne les niveaux présents (`map tiles zoom a-b`).

- [ ] `=` deux fois au-delà du niveau maximum : la carte reste affichée, plus pixelisée, avec `x2` puis `x4` en haut à droite. Un `=` de plus ne change rien.
- [ ] `-` deux fois en dessous du niveau minimum : `/2` puis `/4`. Noter le temps d'affichage à chaque niveau. L'objectif est moins de 1,5 s.
- [ ] Pendant un affichage en `/4`, un message reçu arrive normalement, et le taux d'erreurs du `BEAT` reste comparable.
- [ ] Encore plus bas : grille et marqueurs seuls, instantané, jusqu'à `z3`.
- [ ] Déplacement `;.,/` à chaque échelle, puis `0` pour revenir à sa position.

## Route d'un message et trajet sur la carte (MESSAGING-10, MAP-7)

- [ ] **Première mise à jour :** l'historique des messages repart de zéro. Les contacts, la clé (même identifiant), les canaux et les réglages sont intacts.
      Dans le log : `storage … KB -> up to … conversations kept`, avec moins de conversations qu'avant si la partition est petite.
- [ ] Message reçu par inondation à travers un ou plusieurs routeurs : dans son détail, *Hops* et *Route* (`a1>b2`) concordent.
- [ ] `T` : les sauts, de l'expéditeur vers toi, avec `ok`, `uncertain (n)`, `no position` ou `?`. `Entrée` sur un routeur ouvre sa fiche.
- [ ] `T` encore (firmware avec carte) : la carte cadre tout le trajet. `+` `-` et les flèches marchent, `R` recadre, `` ` `` revient et ta vue d'avant est retrouvée.
- [ ] Les points et les traits correspondent aux vrais routeurs que tu connais sur ton réseau. Un saut orange est une supposition : la vérifier dans la liste.
- [ ] Message reçu en direct : *Route, planned* (« prévue »), trait en pointillés.
- [ ] Après un redémarrage, la route d'un ancien message est toujours là.
- [ ] Sans position pour aucun point : message « Nothing to show ».
- [ ] Firmware sans carte : la liste des sauts s'ouvre, le second `T` affiche « Map not included ».
- [ ] Journal radio : les noms des contacts remplacent les identifiants quand un seul contact correspond.

## Boussole (VALIDATION-4, VALIDATION-10)

Note d'abord ce que tu voyais de travers avant la mise à jour : c'est ce qu'il faut revérifier.

- [ ] À l'arrêt, dehors avec un fix : le cadran reste « nord en haut » (`up = north`) et ne tourne pas tout seul.
- [ ] En marchant normalement : après quelques secondes, `up = my heading`, et la flèche pointe vers le contact par rapport à ta direction.
- [ ] En marchant lentement ou en t'arrêtant moins de 5 s : le cadran ne repasse pas au nord. Arrêté plus de 5 s : retour au nord.
- [ ] Une distance en mètres : le chiffre est grand et l'unité `m` est lisible (avant, c'était un bloc plein).
- [ ] Sous la distance : « position de … » et « par annonce » ou « par message ». L'âge est celui de la position, pas de la dernière annonce.

## Position reçue par message (MESSAGING-11)

- [ ] **Après la mise à jour :** contacts intacts. Log `… contacts loaded (file version 1)`, puis `version 2` après le redémarrage suivant.
- [ ] Un autre Cardputer, sur ta fiche contact : `P` puis `P` envoie `geo:…`. Chez toi, sa position change (fiche, carte, boussole « par message »).
      Log : `position of … updated from a message`.
- [ ] **Depuis l'appli téléphone :** partage ta position dans un message direct vers le Cardputer. Note le texte exact reçu,
      et si la position est prise. Si elle ne l'est pas, envoie-moi ce texte : c'est le format à ajouter.
- [ ] Une position envoyée sur un canal ne change rien. Une phrase comme « 2.5 km » non plus.
- [ ] Après une annonce du contact plus ancienne que son message, la position du message reste (log `ignored: older`).
- [ ] Débrancher la batterie juste après un nouveau contact, puis redémarrer : la liste des contacts est toujours là.

## Aller vers un contact (MAP-2)

- [ ] Fiche d'un contact avec position → `K` : la carte se cadre sur toi et lui, un trait vous relie, l'encadré en bas à droite donne distance et direction.
- [ ] En marchant, le trait et la distance suivent. `R` recadre.
- [ ] `B` : la boussole vers ce contact. `` ` `` revient à la carte, puis à la fiche.
- [ ] Sans GPS : la carte montre le contact, l'encadré dit « ma position ? ».
- [ ] Firmware sans carte : `K` affiche « Map not included ».

## Liste de contacts pleine (VALIDATION-11)

La liste du mode clavier garde 100 contacts. Sur un réseau chargé, elle se remplit vite, routeurs compris.

- [ ] Au-delà de 90 contacts : un message « Contacts almost full » (une seule fois), et le titre de la liste devient `Contacts 9x/100`.
- [ ] À 100 : « Contact list full ». Ensuite, un nouveau contact entendu prend la place du plus ancien non favori.
      Log : `contact list full: <nom> (oldest, not a favourite) moves to the archive for a new contact`.
- [ ] **Le cas du bug :** un ami qui n'était pas dans la liste s'annonce, puis t'écrit. Son message arrive.
- [ ] Un favori n'est jamais remplacé, même s'il est le plus ancien.
- [ ] La conversation d'un contact remplacé reste dans Messages.
- [ ] Après un redémarrage, la liste reprend les mêmes 100 contacts.

## Outils de conversation (RADIO-13, MESSAGING-15, -18, -19, -23)

Vérifié dans le simulateur (`scenarios/messaging_tools.txt`) et par les tests unitaires (temps d'émission comparé au
calculateur de Semtech, raccourcissement, commandes, comptage des échos). À vérifier sur l'appareil :

- [ ] Envoyer un message sur un canal fréquenté : quelques secondes après, la bulle passe à « envoyé · N rel. » en vert.
      Log : `channel message <n> relayed by N repeater(s) heard`. Après une annonce : `advert relayed by N repeater(s) heard`.
- [ ] Pendant la saisie : « 0.4s 0.12% » à droite (temps d'émission, part de la limite horaire de 10 %).
- [ ] `Tab` raccourcit le brouillon (« N caractères gagnés ») ; les @[noms] et positions geo: ne changent pas.
- [ ] `/me salue` → « * salue » (le téléphone le reçoit tel quel) ; `/roll 2d6`, `/flip`, `/poll Midi ? a | b` puis
      des réponses « 1 », « 2 » d'autres nœuds : le compte s'affiche sous le sondage, une voix par personne.
- [ ] `/msg <contact> texte`, `/join #nom`, `/leave` (sur un canal), `/who`, `/nick Nom`, `/help`, une commande inconnue.

## Réactions, réponses rapides, rendez-vous, messages éphémères (MESSAGING-16, -3, MAP-14, MESSAGING-20)

Vérifié dans le simulateur (`scenarios/messaging_tools2.txt`) et par les tests unitaires (variables des réponses
rapides, réactions, minuteurs, effacement par lots sans relire la flash quand rien n'est dû). À vérifier sur l'appareil :

- [ ] Log au démarrage : `MSG    N conversation timer(s), N quick reply(ies) of the user`.
- [ ] Dans une conversation, `Fn+;` puis `1` : « +1 » part (sur un canal « +1 @[nom] ») et une pastille apparaît sous le
      message ; le téléphone d'un autre nœud reçoit le texte tel quel. Une réaction reçue s'affiche aussi en pastille.
- [ ] `/q` : la liste s'ouvre au-dessus de la saisie ; `2` insère « J'arrive, dans N min environ » (contact avec position),
      à relire puis Entrée. `/q+ Batterie {batt}` l'ajoute (en vert), `/q- 7` la retire ; les réponses survivent à un
      redémarrage (fichier `/quick`).
- [ ] `/meet ici` (avec un fix GPS) envoie « [meet] geo:… ici » ; sans fix : « Pas de position ». Entrée sur un message
      avec une position : ligne « À pied » avec distance, direction et minutes.
- [ ] `/expire 30m` : le titre devient « Nom (30m) ». 30 minutes plus tard (horloge réglée par le GPS), les anciens
      messages disparaissent un par un (au plus une écriture flash toutes les 5 s). `/expire off` le coupe ; le réglage
      survit au redémarrage (fichier `/mtimers`). Vérifier qu'aucun « gap » de boucle anormal n'apparaît dans `BEAT`.

## Packs de cartes (MAP-20)

Vérifié par les tests unitaires (TileCatalog : zooms depuis les dossiers, vue depuis info.txt ou un pack ; repli
d'une tuile absente sur un niveau moins détaillé, agrandi jusqu'à ×4), le simulateur (`scenarios/map_packs.txt` : deux
packs dans un même `/tiles`, sans info.txt) et sur l'appareil le 2026-12-10 avec l'ancienne carte (info.txt) : log
`map tiles zoom 10-13, 0 pack(s), first view at ...`, carte affichée. Trois packs réels (Europe, Toulouse, Luxembourg)
produits par `tools/tiles/build_packs.py` et vérifiés dans le simulateur. À vérifier sur l'appareil :

- [ ] Dézipper `europe.zip` et un pack de ville sur la carte SD : log `map pack europe.txt`, `map pack city-....txt`,
      `map tiles zoom 3-15, 2 pack(s)`.
- [ ] Carte : zooms 3 à 15 ; hors de la ville au zoom 10-11, la carte de l'Europe agrandie ; au-delà, la grille et
      « hors zone ».
- [ ] Temps d'affichage au zoom 15 avec beaucoup de villes sur la carte (dossiers `tiles/15` de plusieurs milliers
      d'entrées) : estimer le temps de redessin en déplaçant la carte, et signaler s'il dépasse la seconde.

## Premier démarrage et visite des touches (UX-1, UX-18)

Vérifié par les tests unitaires (47 villes -> réglage radio, fuseau, heure d'été ; règles d'heure d'été Australie et
Nouvelle-Zélande ; étapes de la visite, largeur des cartes), le simulateur (`scenarios/first_start.txt` : Lisbonne en
français, Tokyo hors liste en anglais, liste sans GPS, visite complète et Fn+Q) et sur l'appareil le 2026-11-19
(console `press` + `shot` : visite entière, configuration relancée depuis les réglages sans rien changer).
À vérifier sur l'appareil :

- [ ] Un Cardputer sans réglages (ou après « Configuration de départ ») : log `first start: opening the setup`.
- [ ] Dehors, avec un fix : « GPS : <pays> », Entrée, l'écran Vérifier propose le bon réglage radio et la bonne heure.
      Après Entrée : log `radio set: <preset>` et l'heure du bandeau suit le fuseau.
- [ ] Sans fix : Entrée ouvre la liste ; « Ailleurs » garde les valeurs actuelles.
- [ ] La visite : chaque carte avance avec sa touche, Fn+Q la ferme, Réglages > Visite des touches la relance.
- [ ] Console : `press s fn+; enter` pilote l'interface, `python3 tools/device_shot.py` la capture.

## Captures d'écran par USB, canal de zone, partage auto, morse (UX-3, MESSAGING-21, MAP-3, UX-15)

Vérifié par les tests unitaires (base64 des lignes, geohash contre les valeurs de référence, partage auto, timing du
morse), le simulateur (`scenarios/area_tools.txt`) et, pour UX-3, sur l'appareil le 2026-11-19 (capture réelle de
l'accueil, y compris juste après un flash). À vérifier sur l'appareil :

- [ ] `python3 tools/device_shot.py -o accueil.png` : un PNG de l'écran (x3). Sur d'autres écrans (carte, conversation).
- [ ] `/geo` avec un fix GPS : bandeau « Canal de zone #xxxxx », le canal apparaît dans Messages ; un téléphone qui
      rejoint le même `#xxxxx` reçoit les messages.
- [ ] Réglages → Partage auto 15 min, marcher : log `automatic advert with position (every 15 min while moving)` une fois
      au premier fix, puis au plus toutes les 15 min et seulement après 200 m. Rien à l'arrêt.
- [ ] Détail d'un message → `M` : le texte en morse (son activé) ; une touche l'arrête.

## Sortie du mode téléphone par la série, batterie vide, carte du trajet, aide Fn+H (SYNC-6, POWER-2, MAP-8, UX-2)

Vérifié par les tests unitaires (UnclaimedSerial, BatteryGuard, HelpLine), le simulateur (`scenarios/shortcuts.txt`,
`scenarios/route.txt`) et, pour SYNC-6, sur l'appareil le 2026-11-19 (`boot companion` puis `boot standalone` depuis
la console : retour au mode clavier en 17 s). À vérifier sur l'appareil :

- [ ] Mode téléphone, clavier débranché ou sans appui : dans un terminal série, plus de 10 s après le démarrage, taper
      `boot standalone` + Entrée. Log `serial commands on ...` puis `serial command: back to the keyboard firmware`.
      `help` liste les commandes. Vérifier que la console de secours MeshCore (appui long G0 dans les 8 premières
      secondes) marche toujours : nos commandes ne prennent la série que si personne d'autre ne la lit.
- [ ] Batterie : laisser se décharger sans câble (ou alimentation réglable à 3,25 V) : log `battery N mV: below 3300 mV,
      shutting down in 60 s`, puis écran « Batterie vide », log `deep sleep (wake: G0)`. Au réveil (G0), messages et
      contacts sont là. **Mesurer le courant en veille** : le GPS et le codec restent peut-être alimentés.
- [ ] Carte du trajet d'un message : les autres contacts ne sont plus dessinés, chaque point porte son nom une fois.
- [ ] Fn+H sur l'accueil, le GPS, une conversation (« saisie » : flèches avec Fn) et les réglages en français.

## Heure d'été, position floutée, soleil, records, horloge GPS (UX-6, SECURITY-8, MAP-18, RADIO-18, VALIDATION-12)

Vérifié dans le simulateur (`scenarios/location_tools.txt`) et par les tests unitaires (dates de changement d'heure
UE et Amérique du Nord, grille de floutage, modèle WMM2025 contre les 100 valeurs de test officielles de la NOAA, lever
et coucher du soleil, records, octets GPS périmés après une pause). À vérifier sur l'appareil :

- [ ] Log au démarrage avec l'ancien fichier de réglages : `settings loaded (104/108 bytes)` ; l'heure affichée reste
      juste (UTC+1 → règle Europe : heure d'été en juillet, d'hiver en novembre). Réglages → « Heure d'été » : changer
      la règle change l'heure du bandeau.
- [ ] Réglages → « Précision : environ 1 km », puis GPS → `A` : log `advert sent ... at 48.xx500, 2.xx500 (precision:
      about 1 km)` ; le téléphone d'un autre nœud voit la position arrondie. Remettre « exacte ».
- [ ] GPS (avec fix et heure) : descendre avec `.` : « Lever/couch. » et « Nord magn. » (environ 2° E en France).
      Comparer le lever/coucher à une appli météo (±2 min).
- [ ] Une annonce reçue avec position : bandeau « Record de distance : <nom> » la première fois ; log
      `distance record: <nom> at <d> (<n> hop(s))` ; carte « Routeurs proches » : « Aujourd'hui : … ». Les records survivent au
      redémarrage (fichier `/records`).
- [ ] Horloge GPS : après une opération longue (sauvegarde SD, bench), log `loop held N ms: M stale UART bytes dropped`
      et plus de saut d'horloge de ±20 min (`clock set from GPS (drift ...)`).

## Traceur radio en direct (RADIO-12)

Vérifié dans le simulateur (`scenarios/tracer.txt` : vide au départ, premier trajet vert, routeur chargé rouge, vue
flux, sélection, français, position par GPS, vide après 21 minutes) et par les tests unitaires (fenêtre de 20 minutes,
couleurs, identifiants de 1 et 2 octets, budget de mémoire). À vérifier sur l'appareil, sur un réseau actif :

- [ ] Accueil → page Traceur radio (ou `T`) : « En attente de paquets... » tant que rien n'est entendu.
- [ ] Chaque annonce ou message en flood ajoute son trajet : émetteur → routeurs → moi, en vert au début.
- [ ] Un routeur qui relaie beaucoup passe au jaune puis au rouge (30 paquets en 20 min = rouge).
- [ ] Les noms et positions apparaissent peu à peu (recherche dans l'archive, deux nœuds par image) ; un identifiant
      partagé par plusieurs routeurs est un carré vide, non placé, nom suivi de « ? ».
- [ ] `V` : carte ↔ flux ; `,` `/` : un nœud et ses paquets ; `C` : tout effacer.
- [ ] Après 20 minutes sans paquet, l'écran redevient vide.
- [ ] La ligne `BEAT` garde `gap` normal pendant que l'écran est ouvert (les recherches dans l'archive se font deux par image).

## Menu de navigation (UX-10)

Vérifié dans le simulateur (`scenarios/navigation.txt`, anglais et français, un autre thème) ; toutes les anciennes
séquences de lettres passent toujours. À vérifier sur l'appareil :

- [ ] L'accueil montre le tableau de bord et des points en bas (un par page).
- [ ] `/` et `,` font glisser les pages (animation fluide ? environ 0,16 s) ; chaque page : icône, titre, 2 ou 3 lignes à jour, sa lettre.
- [ ] `Entrée` ouvre la partie de la page ; `` ` `` revient à la même page.
- [ ] `.` ouvre la liste « Menu » ; `;` `.` choisir, `Entrée` ouvrir, les lettres marchent aussi.
- [ ] Les lettres M, C, G, K, N, P, S marchent depuis n'importe quelle page de l'accueil.
- [ ] Firmware sans carte : la page Carte est grisée, « Absent de ce firmware ».

## Thèmes (UX-9)

Vérifié dans le simulateur (`scenarios/themes.txt` : les cinq thèmes intégrés et deux fichiers de `docs/themes`, sur
l'accueil et une conversation) ; le contraste des thèmes intégrés est vérifié par les tests unitaires. À vérifier sur
l'appareil :

- [ ] Réglages → Thème : Sombre, Clair, Contrasté, Nuit, Ambre ; l'écran change aussitôt, partout (barre du haut, listes, bulles).
- [ ] Clair en plein soleil : lisible ? Nuit dans le noir : rien de blanc ni de bleu.
- [ ] Copier `docs/themes/ocean.txt` et `forest.txt` dans `/themes/` de la carte SD, redémarrer : log `theme 'Ocean' loaded from the card`,
      et les deux apparaissent après Ambre.
- [ ] Un fichier avec une faute (`accent = bleu`) : log `theme '<nom>': 1 line(s) ignored, first: line N: not a #RRGGBB colour 'bleu'`.
- [ ] Retirer la carte avec un thème de la carte choisi, redémarrer : log `theme 'Ocean' not found: Dark instead`, l'écran est en Sombre.
- [ ] Après un redémarrage, le thème choisi est conservé.

## Réglages radio hors d'Europe (RADIO-11)

Vérifié dans le simulateur (`scenarios/radio_presets.txt`) et par `python3 tools/radio_presets.py --check`
(comparaison avec l'API de l'application MeshCore). À vérifier sur l'appareil :

- [ ] Réglages → Réglage radio → Entrée : la liste des 24 réglages et « Perso... » à la fin ; le réglage en cours a une `*`.
- [ ] Choisir « Canada » : bannière « Taille ID chemin : 3 octets », et le log `radio set: Canada (preset), 910.525 MHz BW 62.50 SF 7 CR 5`.
      Si un nœud du réseau visé est à portée : les annonces et messages passent.
- [ ] « Perso... » : l'écran Radio perso part des valeurs en cours ; Entrée sur Fréquence, taper `869,618` : le log `radio set: Custom (custom values), 869.618 ...`.
- [ ] Une fréquence hors 868-923 MHz (par exemple 433,375) : bannière « Hors 868-923 MHz », ligne orange, et le log se termine par `OUTSIDE the Cap's 868-923 MHz band`.
- [ ] Une valeur impossible (`2400`) : « Fréquence invalide », rien ne change.
- [ ] Après un redémarrage, le réglage (et les valeurs perso) sont conservés. Remettre « EU/UK Narrow » à la fin.

## Tags « @[nom] » (MESSAGING-13) et mode silencieux (UX-8)

Vérifié dans le simulateur (`scenarios/mentions.txt`, en anglais et en français). À vérifier sur l'appareil, avec un
autre nœud (le téléphone en mode companion, ou un second Cardputer) :

- [ ] Dans une conversation, taper `@` (Maj + 2) : la liste des contacts apparaît au-dessus de la ligne de saisie,
      favoris d'abord, puis les dernières personnes qui ont écrit. Chaque lettre réduit la liste.
- [ ] `Fn+;` / `Fn+.` choisit, `Entrée` insère `@[nom] `, `Fn+`` ` ferme la liste sans quitter la conversation.
- [ ] Le message envoyé s'affiche `@nom` sur fond surligné ; l'application téléphone le reçoit sous la forme `@[nom]`.
- [ ] Depuis l'autre nœud, envoyer sur un canal `@[<nom du Cardputer>] test` : la bulle a un cadre orange, le nom
      ressort en orange, la bannière dit « @ you, <canal> » et le son est celui d'un message privé.
      Log : `channel <canal> msg (... ) , mentions me`.
- [ ] Réglages → Mode silencieux → `pour moi` : écran éteint, un message ordinaire sur un canal ne rallume pas l'écran
      ni ne sonne ; un message privé ou un tag le rallume.
- [ ] Mode silencieux `oui` : rien ne rallume l'écran ni ne sonne ; les messages sont comptés (`*N` en haut).
- [ ] La cloche s'affiche dans la barre du haut dans ces deux modes (barrée en rouge pour `oui`).
- [ ] Après un redémarrage, le réglage est conservé (`settings loaded (N/N bytes)`, deux fois le même nombre ; un fichier d'une ancienne version donne un premier nombre plus petit et le mode reste désactivé).

## Archive des nœuds entendus (MESSAGING-12, étapes 1 à 5)

Tout nœud entendu (personnes, routeurs, salons, capteurs) est gardé sur la flash, dans `/nodes/0` à `/nodes/7`.
Seules les personnes entrent d'elles-mêmes dans la liste de 100 contacts ; les routeurs restent dans l'archive.
Vérifié sur l'appareil le 2026-11-18 sans autre nœud radio à portée : démarrage, tâche d'écriture, 1 000 nœuds
fictifs (`nodes fill`), pauses de `loop()` sous 175 ms. **Reste à vérifier avec un vrai réseau :**

- [ ] Au démarrage : `node archive: /nodes, 128 buckets of 42, up to 5376 nodes; writes from a task on core 0`.
- [ ] Après quelques minutes sur un réseau : console `nodes` → `archive ? nodes, N waiting, W writes, A added, 0 dropped, 0 failed`.
      `nodes count` donne le nombre de nœuds (et le temps : environ 3 s écran allumé, 6 à 9 s éteint).
- [ ] Un routeur qui s'annonce n'apparaît plus dans Contacts (il est dans l'archive), mais son nom reste affiché
      dans le journal des paquets et sur le trajet d'un message.
- [ ] **Le cas du bug :** un ami sorti de la liste (remplacé, ou retiré puis réentendu ailleurs) t'écrit : le message
      arrive, l'accusé de réception part, et l'ami revient dans Contacts.
      Log : `<nom> back from the archive into the contacts (n/100)`.
- [ ] Écrire dans une conversation dont le contact a quitté la liste : le message part (le contact revient).
- [ ] `boot companion` puis retour, ou `reboot` : `nodes` après redémarrage, `0 failed`, les nœuds sont toujours là.
- [ ] Pendant une rafale d'annonces, la ligne `BEAT` garde `gap` sous 200 ms.
- [ ] `nodes fill 300 2` (300 nœuds fictifs, 2 par seconde) : `0 dropped` ; puis `nodes wipe` pour les effacer
      (efface toute l'archive : les vrais nœuds reviennent quand ils s'annoncent).

À m'envoyer : le log complet depuis le démarrage, les lignes `nodes`, et le résultat de chaque case.

## Bancs d'essai de la flash (console `bench`)

- `bench store dir=fan task=1 mhz=80` : les fichiers de l'archive (128 compartiments), écriture dans une tâche.
- `bench fsops files=48 dir=sub` : chaque opération de LittleFS (créer, lire, renommer, effacer) selon le nombre de fichiers.
- `bench ecdh` : le calcul de clé partagée de MeshCore à 240 et 80 MHz.
- `bench clean` : efface ce qu'un banc interrompu aurait laissé. Résultats de référence : `docs/storage/NODES.md`.

## Télémétrie (MESSAGING-25)

- [ ] Fiche d'un contact, **T** : écran « Télémétrie », « demande... » puis « réponse en x s » avec batterie, température
      (et position + distance s'il la partage). Log : `telemetry asked from <nom>` puis `telemetry of <nom>: n bytes`.
- [ ] Un contact hors de portée : « sans réponse (8 s) » ou plus (le délai suit la distance), puis **T** redemande.
- [ ] Depuis l'application du téléphone (un autre nœud), demander la télémétrie du Cardputer :
      Réglages > Télémétrie pour = personne → pas de réponse, log `not answered` ;
      = tous → batterie et température dans l'appli ; avec Partager position = oui → la position aussi (arrondie selon
      Précision) ; = favoris → réponse seulement si ce nœud est en favori sur le Cardputer.
- Vérifié sur l'appareil le 2026-12-11 : la demande part, « sans réponse » au bout de 9 s (relais de test). À voir : une
  vraie réponse, et l'appli qui interroge le Cardputer.

## Trace du trajet (MESSAGING-5)

- [ ] Écrire à un contact éloigné (pour que son trajet soit connu), puis sur sa fiche **R** : « Trace du trajet »,
      « en cours... » puis chaque lien `moi>relais`, `relais>relais`... avec son SNR et un mot (bon / moyen / faible / à la
      limite). Log : `trace to <nom>: n repeater ID(s)` puis `trace back after x ms: n links, weakest y dB`.
- [ ] Comparer avec le *trace path* de l'application du téléphone vers le même contact : mêmes relais, SNR voisins.
- [ ] Un voisin direct : « Voisin direct / Aucun relais à tracer » ; un contact sans trajet : « Trajet inconnu ».
- Vérifié sur l'appareil le 2026-12-11 : la notice « Trajet inconnu » (aucun des contacts n'avait de trajet connu).

## QR codes pour l'application (MESSAGING-1 / -2)

- [ ] Contacts, **Q** : « Mon contact » en QR code. Dans l'appli MeshCore : Ajouter un contact > Scanner un QR code →
      le Cardputer apparaît avec son nom.
- [ ] Messages, sur un canal privé, **Q** : QR code + clé en texte ; l'appli le scanne et rejoint le canal (les messages
      passent dans les deux sens). Sur Public : « Le canal de tout le monde ».
- Vérifié le 2026-12-11 : une capture de l'écran du Cardputer (`tools/device_shot.py`) se décode (OpenCV) en
  `meshcore://contact/add?name=...&public_key=6120...&type=1`. À faire : le scan avec un vrai téléphone.

## Chercher un contact (MESSAGING-14)

- [ ] Contacts, **S** puis quelques lettres (ex. `seb` pour Sébastien) : la liste se réduit ; `;` `.` déplacent,
      Entrée ouvre la fiche, retour arrière efface une lettre, **`** réaffiche tout le monde.
- [ ] Messages > nouveau (**N**) : taper directement des lettres filtre « Écrire à... ».
- Vérifié sur l'appareil le 2026-12-11 : `bdrc` → 3 contacts, `fr` → 43.

## Administrer un relais (MESSAGING-4)

- [ ] Relais proches (**N** depuis l'accueil), **R** pour chercher, puis sur un relais **L** : saisir le mot de passe
      (étoiles), Entrée. Log : `login sent to <relais>` puis `logged in to <relais> (admin)` ou `(guest)`.
- [ ] **S** : batterie, en marche depuis, paquets reçus / émis, temps d'émission, bruit ; comparer avec l'appli.
- [ ] **N** : les relais qu'il entend, du plus fort au plus faible.
- [ ] **C** : réponse « OK - clock set... » (ou « clock cannot go backwards » s'il est déjà à l'heure).
- [ ] **A** : « OK - Advert sent », l'annonce du relais est entendue juste après.
- [ ] **R** une fois : demande de confirmation ; deux fois : le relais redémarre (pas de réponse, normal).
- [ ] Mauvais mot de passe : « pas de réponse » après quelques secondes, Entrée pour réessayer.
- [ ] Invité : **S** répond, **C** / **A** restent sans réponse (réservés aux admins).
- Non vérifié sur un vrai relais (pas de mot de passe disponible pour les essais).

## Sécurité : SOS, veille, envoi différé, sauvegarde chiffrée (batch D)

- [ ] Mettre un ou deux amis en favoris. Page Sécurité (**O**), SOS : Entrée → « Lancer le SOS ? », Entrée encore →
      les favoris reçoivent « SOS de <nom> n°1 : lat,lon bat N% ... », « SOS » rouge en haut ; à nouveau à chaque
      intervalle. Log : `SOS sent to n of n target(s)`.
- [ ] Redémarrer (`reboot`) pendant le SOS : log `SOS still on after the restart`, un nouveau SOS part tout de suite.
- [ ] Entrée sur la ligne SOS : « SOS arrêté », plus aucun message.
- [ ] Depuis un autre appareil, envoyer « SOS test » au Cardputer en mode silencieux : alarme + écran allumé.
- [ ] Veille après 1 h, ne rien toucher : « Tout va bien ? » avec bips pendant 5 min, puis message aux favoris ;
      une touche pendant les 5 min annule.
- [ ] Message privé à un contact éteint : « en attente » après 3 essais ; rallumer le contact (son annonce) →
      le message repart seul et passe à « reçu ». Log : `<nom> heard: message n sent again`.
- [ ] Réglages > Sauvegarder sur SD avec une phrase : `n fichiers, chiffrés` ; Restaurer : demande la phrase, une
      mauvaise → « Mauvaise phrase (rien n'a changé) », la bonne → redémarrage, même identité. Sans phrase : comme avant.
- Vérifié sur l'appareil le 2026-12-11 : console `crypto` (10 000 itérations PBKDF2 en 533 ms), page Sécurité.

## Batterie, économie, mouvement (batch E)

- [ ] Sur batterie (débranché) 30 min : Réglages > Système > Autonomie restante passe de « mesure en cours... » à
      « environ N h MM » ; noter l'écart avec la durée réelle sur une décharge complète (POWER-4).
- [ ] Réglages > Économie batterie : oui → veille 15 s, luminosité faible, partage auto non ; non → les anciens réglages.
- [ ] Console `imu` : environ 1 g sur z à plat écran vers le haut, environ -1 g écran vers le bas.
- [ ] Mouvement « réveil + muet », écran éteint : soulever le Cardputer → l'écran s'allume (log `picked up: wake the
      screen`) ; le secouer 3 fois → idem ; le poser à l'envers 2 s → `face down: quiet`, écran éteint, un message reçu
      ne sonne pas ; le retourner → `face up: sounds back`.
- [ ] Watchdog : log `loop watchdog: 30 s` au démarrage ; aucune remise à zéro intempestive en usage normal (carte, SD).
- Vérifié sur l'appareil le 2026-12-11 : IMU BMI270 détecté à 0x69 (type 6), lecture z 0,98 g à plat ; watchdog actif.

## Traces GPX et exports (batch F)

- [ ] Dehors, écran GPS, **T** : « Enregistrement de la trace », `TRK` en haut ; marcher 5 min ; **T** : « Trace
      enregistrée, N points ». Ouvrir `/tracks/AAAAMMJJ-HHMM.gpx` dans une appli de cartes : le chemin suivi.
- [ ] Retirer la carte pendant l'enregistrement : « Trace arrêtée », le fichier reste lisible jusqu'au dernier point.
- [ ] Réglages > Exporter sur SD : `/export/contacts.csv` s'ouvre dans un tableur (accents, virgules corrects) ;
      `/export/messages/` : un fichier par conversation, du plus ancien au plus récent.
- Non lancé sur l'appareil pendant les essais : ces fichiers écrivent les données de l'utilisateur en clair sur sa carte.

## Test de portée et chercheur de signal (batch G)

- [ ] Relais proches (**N**), **R** : la liste ; sur un relais **G**, Entrée : « Test de portée lancé » ; toutes les
      10 s « Il m'entend » / « Je l'entends » en dB. S'éloigner : les SNR baissent puis « sans réponse ».
      `/rangetest/AAAAMMJJ-HHMM_<relais>.csv` s'ouvre dans un tableur (heure, position, distance, réponse, SNR).
- [ ] **G** sur la fiche d'une personne (qui t'autorise sa télémétrie) : « Je l'entends » en dB, « Il m'entend : non
      mesuré », la distance d'après sa position partagée.
- [ ] Carte après un test de portée : un point par sonde (couleur selon la liaison), une croix pour chaque perte ;
      après une trace GPX : le parcours en ligne orange.
- [ ] **F** sur le même relais : la jauge bouge à chaque paquet de lui, **P** provoque une réponse, le bip accélère en
      approchant (**B** le coupe).

## Rapport de plantage (VALIDATION-2)

- [ ] Console `crash test now` : le Cardputer redémarre. Au démarrage suivant, le log montre
      `the previous session ended with a panic` puis les dernières lignes entre
      `---- [CPADV] previous session, before the reset ----` et `---- [CPADV] end of the previous session ----`.
- [ ] À l'écran pendant 8 s : « Redémarré après un problème », « Rapport : dossier /crash de la SD » (avec une carte SD).
- [ ] Sur la carte SD : `/crash/1.txt` (version, cause du redémarrage, log) ; le test suivant écrit `/crash/2.txt`.
- [ ] Console `crash` : affiche le dernier rapport (`---- /crash.txt ----` … `---- end ----`).
- [ ] Un redémarrage normal (`reboot`, bouton, flash) n'affiche **aucun** rapport.
- Vérifié sur l'appareil le 2026-12-11 : replay au démarrage, `/crash/1.txt` sur la SD, commande `crash`.

## Endurance avec touches au hasard (VALIDATION-14, `tools/soak.py`)

- `python3 tools/soak.py --minutes 30` (port `/dev/ttyACM0` par défaut, `-p COM5` sous Windows) : met la protection
  `soak on` (rien n'est émis, aucun réglage, contact, canal, minuteur ni réponse rapide ne change, pas de passage en
  mode téléphone), tape des touches au hasard, relève le tas toutes les 30 s.
- Résultat : `PASS` ou `FAIL` (redémarrage, tas qui baisse régulièrement, console muette 2 min), écrans visités, écrans
  les plus lents, avertissements. Log complet dans `soak.log` ; `--seed N` rejoue les mêmes touches.
- La protection disparaît au redémarrage ; `soak off` l'enlève sans redémarrer.
- Fait le 2026-12-11 (graine 20261211, 30 min) : `PASS`, 9 958 touches, aucun redémarrage, tas stable (155 256 octets
  au début et à la fin), 295 actions bloquées. Carte la plus lente : jusqu'à ~1,8 s par touche dézoomée hors des packs (MAP-21).

## Phase 1 — firmware companion (`cardputer_adv_companion_ble`)

- [ ] Au démarrage, le log contient `BOARD  board begin` puis `M5Unified board id=... (ADV=...)` avec les deux nombres identiques.
- [ ] Ce firmware n'utilise **pas** le clavier (seulement le bouton G0 sur le côté) : c'est normal.
- [ ] GPS : éteint tant qu'il n'est pas activé dans l'appli ; log `GPS detected` ou `No GPS detected` au démarrage.
- [ ] Le log indique `Cap LoRa-1262 detected` (ou `assuming Cap LoRa868` si c'est un Cap 868).
- [ ] Si Cap 1262 : la ligne `PI4IOE dir=... -> P0 HIGH (ok)`.
- [ ] La ligne `RADIO  SX1262 OK: 869.618 MHz ...`. Sinon, noter le code d'erreur affiché juste avant.
- [ ] L'écran affiche l'interface MeshCore (texte lisible, pas à l'envers, pas décalé).
- [ ] L'appli MeshCore sur le téléphone trouve l'appareil en Bluetooth ; le code PIN s'affiche sur l'écran.
- [ ] Un message envoyé depuis le téléphone (via le Cardputer) est reçu par un autre nœud, et inversement.
- [ ] Le niveau de batterie affiché dans l'appli est plausible (3,3 à 4,2 V).

## Phase 2 — firmware autonome (`cardputer_adv_standalone`)

- [ ] L'écran d'accueil s'affiche avec la barre d'état en haut et la ligne d'aide en bas.
- [ ] Le log indique `TCA8418 keyboard ready`.
- [ ] `S` ouvre les Réglages, `` ` `` revient à l'accueil. `M`, `C`, `G`, `K` ouvrent les écrans « Phase x ».
- [ ] Dans les Réglages : `;` et `.` montent et descendent, `,` et `/` changent la valeur.
- [ ] Renommer l'appareil : Entrée sur « Nom », effacer, taper un nom avec un accent (Alt+e donne é,
      appuyer encore pour è ê ë), Entrée. Le nouveau nom apparaît sur l'accueil.
- [ ] Fn + `` ` `` dans la saisie annule sans enregistrer.
- [ ] Chaque touche du clavier tapée dans la saisie du nom donne le bon caractère, Shift compris
      (tester toutes les lettres, chiffres et symboles ; noter celles qui sont fausses).
- [ ] Éteindre et rallumer : les réglages sont conservés (log `settings loaded`).
- [ ] Veille écran à 15 s : l'écran s'éteint, une touche le rallume (sans exécuter la touche).
- [ ] Réglages > Système : la mémoire libre et le temps « Allumé depuis » se mettent à jour.
- [ ] Laisser tourner 1 h : dans le log, la ligne `heap free ... min ...` toutes les minutes ne baisse pas régulièrement.

## Phase 3 — messagerie autonome (`cardputer_adv_standalone`)

Il faut un **second nœud MeshCore** (téléphone + appli avec un autre appareil, ou un autre Cardputer).

- [ ] Au démarrage, le log contient `mesh ready: ... contacts` puis, 3 s après, `advert sent (flood)`.
      Premier démarrage : `new identity created (saved)`.
- [ ] Le second nœud voit apparaître le Cardputer dans ses contacts (avec le nom choisi dans Réglages).
- [ ] Quand le second nœud s'annonce, un bandeau « Nouveau contact » apparaît et il est listé dans `C`.
- [ ] Message reçu du second nœud : bandeau + double bip, pastille orange sur l'accueil, compteur `*1` en haut.
- [ ] `M` → la conversation est en haut de la liste ; Entrée l'ouvre ; la pastille disparaît.
- [ ] Répondre (texte avec accents Alt+e…) : la bulle passe de « envoyé » à « reçu » (vert) en quelques secondes.
- [ ] Éteindre le second nœud et envoyer : « renvoyé » puis « échec » (rouge) au bout de ~30 s, bandeau + son grave.
- [ ] Canal Public : un message envoyé depuis l'appli sur Public arrive dans « Public » avec le nom de l'expéditeur.
- [ ] `J` puis `test` (devient `#test`) ; rejoindre le même canal `#test` dans l'appli : les messages passent
      dans les deux sens. **À vérifier : la clé des canaux #nom doit être la même que celle de l'appli.**
- [ ] Contacts : `F` met en favori (étoile, remonte en haut), `D` deux fois supprime.
- [ ] Fiche contact (Entrée) : chemin, « entendu il y a… ». Avec position du contact et GPS : distance et cap.
- [ ] 20 messages échangés dans les deux sens sans erreur ; statut « reçu » sur chacun.
- [ ] Éteindre / rallumer : conversations, messages, contacts et canaux toujours là (log `contacts loaded`).
- [ ] Écran en veille : un message reçu rallume l'écran avec le bandeau.
- [ ] Laisser tourner 1 h avec du trafic : la ligne `heap free ... min ...` du log reste stable.

## Phase 4 — GPS et boussole (`cardputer_adv_standalone`)

À faire **en extérieur**, ciel dégagé.

- [ ] Au démarrage, le log indique `GPS: NMEA detected at 115200 baud` (ou une autre vitesse).
      Si `GPS: listening at ...` tourne en boucle sans détection : noter les vitesses essayées et
      les éventuelles `checksum errors` (câblage / broches RX-TX inversées).
- [ ] `G` : l'état passe de « recherche... » (orange) à « fix 3D » (vert) en moins de 60 s à froid.
      Noter le temps exact et le nombre de satellites.
- [ ] Les coordonnées correspondent à ta position (comparer avec le téléphone), altitude plausible.
- [ ] En marchant : la vitesse et la direction s'affichent ; à l'arrêt « à l'arrêt ».
- [ ] L'heure de la barre d'état devient correcte toute seule (log `clock set from GPS`).
- [ ] `A` sur l'écran GPS : le second nœud reçoit l'annonce avec la position (visible sur sa carte).
- [ ] Réglages > « Partager position » = oui : les annonces suivantes contiennent la position.
- [ ] Un contact qui partage sa position : la liste des contacts affiche sa distance ; la distance
      est cohérente avec celle de l'appli MeshCore.
- [ ] Fiche contact → `B` : la boussole pointe vers lui. Immobile : « haut = nord » (tenir le Cardputer
      orienté nord pour vérifier). En marchant : la flèche est relative à la direction de marche.
- [ ] `,` `/` dans la boussole passent d'un contact à l'autre.
- [ ] `R` deux fois sur l'écran GPS : redémarrage à froid (log `cold restart sent`), le fix revient.

## Phase 5 — carte hors ligne (`cardputer_adv_standalone_map`, en option)

- [ ] Sans carte SD : le log indique `SD: no card (map disabled, everything else works)` ; `K` affiche la
      grille avec « Pas de carte sur la SD » ; messagerie et GPS fonctionnent normalement.
- [ ] Préparer la carte SD avec `tools/tiles` (voir `tools/tiles/README.md`) puis redémarrer :
      log `SD: map tiles zoom 12-15 around ...`.
- [ ] `K` : la carte s'affiche centrée sur ta position (ou sur la zone si pas encore de fix GPS).
- [ ] `=` / `-` zooment, `;` `.` `,` `/` déplacent, `0` recentre sur toi. Chaque affichage en moins de 300 ms
      (impression visuelle ; la durée est mesurée par le firmware).
- [ ] Ta position (point bleu) et les contacts qui partagent la leur (triangles orange) sont au bon endroit.
- [ ] **Pendant l'affichage de la carte, un message envoyé par le second nœud arrive quand même**
      (la radio et la carte SD partagent le même bus).
- [ ] Le firmware sans carte (`cardputer_adv_standalone`) : `K` affiche « Carte non incluse ».

## Phase 6 — finitions

### Démo sans module LoRa (`cardputer_adv_demo`)

- [ ] Au démarrage : bandeau « Mode démo », log `DEMO mode: no radio, simulated contacts and GPS`.
- [ ] Bob a laissé un message de bienvenue ; lui répondre : « reçu » puis sa réponse quelques secondes après.
- [ ] Toutes les 1 à 2 minutes : un message sur Public, un message privé ou un voisin entendu (bandeau + son).
- [ ] `G` : « recherche » puis fix au bout de 20 s ; la position tourne autour de Colomiers.
- [ ] Contacts : distances affichées ; boussole vers Bob (Toulouse, ~9 km à l'est).
- [ ] Le son des notifications sort du haut-parleur ; Réglages > Son = non le coupe.

### Pour tous les firmwares autonomes

- [ ] Réglages > Luminosité : faible / moyenne / forte change immédiatement l'écran.
- [ ] Sans carte SD : « Sauvegarder sur SD » est grisé (« pas de SD »).
- [ ] Avec carte SD : Sauvegarder → phrase secrète (Entrée à vide : en clair) → bandeau « Sauvegarde faite » ; le
      fichier `cardputer_backup.bin` est sur la SD.
- [ ] Changer le nom, puis Restaurer (Entrée deux fois) → redémarrage, l'ancien nom et les contacts reviennent.
- [ ] Après un flash complet + restauration : **la même identité** (les autres nœuds te reconnaissent).
- [ ] Écran éteint : log `screen off, CPU 80 MHz`, puis une touche le rallume normalement.
- [ ] Autonomie : charger à 100 %, laisser tourner une journée d'usage normal, noter le % de la ligne
      `bat` du log toutes les heures (ou Réglages > Système).
- [ ] Batterie à 10 % : bandeau « Batterie faible » et son grave, une seule fois.

### Installation par M5Burner et M5Launcher

- [ ] M5Burner : un `.bin` de la release ajouté en firmware personnalisé (adresse 0x0) démarre normalement.
- [ ] M5Launcher : copier `cardputer_adv_demo-v0.6.1.bin` sur la SD, l'installer depuis le lanceur.
      Le firmware démarre ; log `storage ... KB -> up to N conversations kept` avec plusieurs Mo.
- [ ] Sous M5Launcher : envoyer quelques messages, éteindre/rallumer : l'historique est conservé.
- [ ] Revenir au lanceur puis relancer le firmware : réglages et messages toujours là.
