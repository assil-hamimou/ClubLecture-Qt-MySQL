# Club de lecture — Phase 2

Application de bureau en C++17 avec Qt 6 Widgets, Qt SQL, Qt Network et MySQL.

## Fonctionnalités

- Administrateur : gestion du catalogue et des séances, ajout de bibliothécaires et modification des accès des adhérents.
- Bibliothécaire : ajout, consultation et suppression des livres, création et suppression des séances.
- Adhérent : inscription, consultation du catalogue, réservation et annulation avant le début d’une séance.
- Quatre salles de 30, 30, 30 et 50 places. Les créneaux et les capacités sont contrôlés.

## Interface

Le personnel choisit le livre, la salle et les horaires. La capacité apparaît à côté du nom de la salle.

![Formulaire Qt de création d’une séance de lecture](docs/seance.png)

## Réserver la dernière place

La méthode [reserve](main.cpp#L450) verrouille la séance dans une transaction MySQL, vérifie son heure de début et compte les inscriptions avant d’ajouter une réservation. La contrainte unique sur la séance et le membre empêche une double inscription.

Le [projet console](https://github.com/assil-hamimou/club-lecture-cpp) présente la première version du club, centrée sur les emprunts.

## Fichiers

- `main.cpp` contient les classes et les fenêtres Qt.
- `ClubLecture.pro` permet de compiler avec qmake.
- `ClubLecture.cbp` est le projet Code::Blocks configuré pour MSYS2 UCRT64 sous Windows.
- `schema.sql` crée les tables MySQL et les quatre salles. Aucun compte ni aucune réservation ne sont fournis.

## Installation

Installer Qt 6 avec Widgets, SQL, Network et le pilote QMYSQL, un compilateur C++ compatible et MySQL. Sous Windows, le projet Code::Blocks utilise les bibliothèques de `C:/msys64/ucrt64`. Adapter ces chemins si nécessaire.

Importer `schema.sql` dans MySQL avec un compte autorisé à créer la base. Créer ensuite un compte MySQL dédié à l’application avec les droits SELECT, INSERT, UPDATE et DELETE sur `club_lecture`. Choisir un mot de passe local unique.

## Compilation et démarrage

Ouvrir `ClubLecture.cbp` dans Code::Blocks avec le compilateur MSYS2 UCRT64, ou utiliser qmake dans un terminal configuré pour Qt :

```powershell
qmake6 ClubLecture.pro
mingw32-make
```

Avant de lancer l’exécutable, définir les variables d’environnement suivantes dans le terminal local.

- `CLUB_DB_HOST` : hôte MySQL, par défaut 127.0.0.1.
- `CLUB_DB_PORT` : port MySQL, par défaut 3306.
- `CLUB_DB_USER` et `CLUB_DB_PASSWORD` : identifiants du compte MySQL dédié.
- `CLUB_BOOTSTRAP_EMAIL` et `CLUB_BOOTSTRAP_PASSWORD` : email et mot de passe choisis localement pour créer le premier administrateur. Utiliser au moins huit caractères et retirer ces variables après la création.

Le mot de passe administrateur est haché par l’application avant son insertion. Ne jamais publier les valeurs des variables ni les fichiers contenant des identifiants. Le lancement suivant fonctionne sans les variables de création de l’administrateur.

Pour qmake sous Windows, l’exécutable se trouve généralement dans `release/ClubLecture.exe`. Les DLL Qt et le pilote MySQL doivent être accessibles à l’exécution.
