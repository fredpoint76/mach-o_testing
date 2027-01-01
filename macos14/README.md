# Applications de macOS 14 (arm64)

Ces programmes ouvrent de vraies applications d'Apple pour arm64, comme TextEdit ou la
Calculette, sur notre noyau Linux. Elles s'affichent, et reçoivent le clavier et la souris.
Le serveur de fenêtres, les bibliothèques et les services sont ceux de macOS 14.6.1.

Pour s'en servir, il suffit des commandes de `mach-o_scripts` :

```sh
./do-macos14-disk.sh --download   # une seule fois : 14,8 Go à télécharger
./do-macos14-app.sh TextEdit
```

Aucun fichier d'Apple n'est dans ce dépôt, et il ne faut pas en ajouter.

## Ce qui se passe au démarrage

1. `init` prépare la machine virtuelle : modules du noyau, disque de macOS, dossiers.
   Il lance ensuite les lignes du fichier `/cmd`.
2. `session` ouvre une session avec un écran, comme `loginwindow` sur un Mac.
3. `mini-launchd` remplace `launchd` : il tient la liste des services, et démarre ceux
   d'Apple à la première demande.
4. `window-server` lance le serveur de fenêtres de macOS, sans carte graphique.
5. `display` lance l'application, puis recopie l'écran pour `display-linux`, qui l'affiche
   et renvoie le clavier et la souris.

| Fichier | Rôle |
| --- | --- |
| `stubs.c`, `iosurface.c` | ce qu'un Mac possède et que la machine virtuelle n'a pas : carte graphique, images partagées, autorisations |
| `with-stubs.c` | met ces remplaçants dans un programme |
| `display.h` | ce que `display` et `display-linux` partagent |
| `images.py`, `links.py`, `zbitmap.c` | servent à fabriquer le disque |
| `screen.py` | attend une fenêtre, tape, clique, prend une image de l'écran |
| `tbd.py` | dit à l'éditeur de liens quelles fonctions d'Apple sont utilisées |

## Chercher une panne

`logs/console-macos14.txt` contient tout ce que disent macOS et ces programmes. Les
messages `Connection invalid` viennent de services d'Apple qui ne sont pas lancés : ils
sont normaux.

Pour voir toutes les demandes faites à `mini-launchd`, ajoutez `-v` juste après son nom
dans `macos14_start` (`do-config.sh`). Une demande qui finit par `error 3` cherche un
service absent. S'il manque vraiment à l'application, ajoutez son nom à `MACOS14_JOBS`,
dans le même fichier : c'est celui d'un fichier de `LaunchDaemons` ou de `LaunchAgents`,
sans `com.apple.`.

Pour agir sur une application ouverte avec `do-macos14-app.sh`, depuis un autre terminal :

```sh
python3 screen.py ../../qemu/macos14.qmp click:700,500 type:Bonjour picture:/tmp/ecran.png
```

## Passer à une autre version de macOS

Trois choses dépendent de la version 14.6.1 (23G93) :

- les adresses au milieu de `stubs.c`. `METAL_WAIT_START` et `METAL_WAIT_END` entourent le
  premier bloc de `WSSystemCanCompositeWithMetal` dans SkyLight, et `SET_DEBUG_OPTIONS`
  est `WSFlatteningSetDebugOptions`. Avec de mauvaises adresses, le serveur de fenêtres
  s'arrête au bout de 30 secondes ;
- la forme des images partagées, dans `iosurface.c` ;
- le nom du fichier `MACOS14_APPLICATIONS`, dans `do-config.sh`.

## Applications essayées

| Application | Résultat |
| --- | --- |
| TextEdit, Calculator, Chess, Font Book, Script Editor | la fenêtre s'ouvre |
| Stickies, Dictionary, Activity Monitor | l'application s'arrête en démarrant |
| Preview | aucune fenêtre sans document à ouvrir |

Pour Chess, Font Book et Script Editor, seule l'ouverture est vérifiée.

## Limites connues

- Le clavier est celui des États-Unis : avec un clavier français, la touche A donne Q.
- Il n'y a ni son, ni réseau, ni carte graphique : une application qui dessine avec Metal
  ne marche pas.
- Les fenêtres pour ouvrir et enregistrer un fichier demandent un service qui n'est pas lancé.
- Sur un PC, tout le code arm64 est traduit : compter une minute avant la fenêtre.
