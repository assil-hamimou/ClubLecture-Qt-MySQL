#include <QCryptographicHash>
#include <QUuid>
#include <QtNetwork/QPasswordDigestor>
#include <QtSql>
#include <QtWidgets>
#include <memory>

class Utilisateur {
  public:
    virtual bool gereMembres() const { return false; }
    virtual ~Utilisateur() = default;
    virtual bool gereCatalogue() const = 0;
    virtual bool reservePlaces() const = 0;
};
class Personnel : public Utilisateur {
  public:
    bool gereCatalogue() const override { return true; }
    bool reservePlaces() const override { return false; }
};
class Administrateur : public Personnel {
  public:
    bool gereMembres() const override { return true; }
};
class Bibliothecaire : public Personnel {};
class Adherent : public Utilisateur {
  public:
    bool gereCatalogue() const override { return false; }
    bool reservePlaces() const override { return true; }
};

class ClubWindow : public QMainWindow {
    QSqlDatabase db;
    QWidget *root = nullptr;
    QVBoxLayout *layout = nullptr;
    int userId = 0;
    QString role, nom;
    std::unique_ptr<Utilisateur> utilisateur;
    const QString style = R"(
        QWidget {font-family: 'Segoe UI'; font-size: 14px; color:#372e25; background:#f4ead7;}
        QMainWindow {background:#f4ead7;}
        QLabel#heading {font-size:28px; font-weight:600; color:#315843; padding:10px;}
        QLabel#sub {font-size:15px; color:#71563e; padding:4px;}
        QPushButton {background:#315843; color:white; border:0; border-radius:8px; padding:10px 18px; font-weight:600;}
        QPushButton:hover {background:#47745a;}
        QLineEdit,QComboBox,QDateTimeEdit,QSpinBox {background:#fffaf0; border:1px solid #bca88b; border-radius:6px; padding:8px;}
        QTableWidget {background:#fffaf0; alternate-background-color:#eee2cb; gridline-color:#d4c5a9; border:1px solid #c8b694;}
        QHeaderView::section {background:#6a4934; color:white; padding:9px; border:0;}
    )";
    QSqlQuery query(const QString &sql, const QVariantList &args = {}) {
        QSqlQuery q(db);
        if (!q.prepare(sql))
            throw QString("Impossible de préparer la requête.");
        for (const QVariant &a : args)
            q.addBindValue(a);
        if (!q.exec()) {
            if (q.lastError().nativeErrorCode() == "1062")
                throw QString("Cette entrée existe déjà.");
            throw QString("Opération impossible. Vérifiez les données et la connexion à MySQL.");
        }
        return q;
    }
    QString legacyHash(const QString &password, const QString &salt) {
        QByteArray h = (salt + password).toUtf8();
        for (int i = 0; i < 100000; i++)
            h = QCryptographicHash::hash(h, QCryptographicHash::Sha256);
        return QString::fromLatin1(h.toHex());
    }
    QString derivePassword(const QString &password, const QString &salt) {
        return QString::fromLatin1(QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                                                      password.toUtf8(), salt.toUtf8(),
                                                                      600000, 32)
                                       .toHex());
    }
    QString passwordHash(const QString &password) {
        QString salt = QUuid::createUuid().toString(QUuid::WithoutBraces);
        return "pbkdf2-sha256-600000:" + salt + ":" + derivePassword(password, salt);
    }
    bool matches(const QString &password, const QString &stored) {
        QStringList parts = stored.split(':');
        // Les comptes de la phase 2 restent utilisables.
        if (parts.size() == 2)
            return legacyHash(password, parts[0]) == parts[1];
        return parts.size() == 3 && parts[0] == "pbkdf2-sha256-600000" &&
               derivePassword(password, parts[1]) == parts[2];
    }
    void error(const QString &s) { QMessageBox::warning(this, "Club de lecture", s); }
    void clearPage() {
        if (root) {
            takeCentralWidget();
            root->deleteLater();
        }
        root = new QWidget;
        setCentralWidget(root);
        layout = new QVBoxLayout(root);
        layout->setContentsMargins(32, 24, 32, 24);
        layout->setSpacing(12);
    }
    void heading(const QString &s) {
        QLabel *l = new QLabel(s);
        l->setTextFormat(Qt::PlainText);
        l->setObjectName("heading");
        layout->addWidget(l);
    }
    QPushButton *button(const QString &s, QHBoxLayout *row, std::function<void()> fn) {
        auto b = new QPushButton(s);
        row->addWidget(b);
        connect(b, &QPushButton::clicked, this, fn);
        return b;
    }
    QLineEdit *field(QFormLayout *form, const QString &label, bool secret = false) {
        auto e = new QLineEdit;
        if (secret)
            e->setEchoMode(QLineEdit::Password);
        form->addRow(label, e);
        return e;
    }
    void login() {
        userId = 0;
        role.clear();
        nom.clear();
        utilisateur.reset();
        clearPage();
        heading("Club de lecture");
        QLabel *sub = new QLabel("Bienvenue dans votre bibliothèque");
        sub->setObjectName("sub");
        layout->addWidget(sub);
        auto form = new QFormLayout;
        layout->addLayout(form);
        auto email = field(form, "Email");
        auto pass = field(form, "Mot de passe", true);
        auto row = new QHBoxLayout;
        layout->addLayout(row);
        button("Connexion", row, [=] {
            try {
                auto q = query("SELECT id,nom,role,password_hash FROM users WHERE email=?",
                               {email->text().trimmed()});
                if (!q.next() || !matches(pass->text(), q.value(3).toString())) {
                    error("Identifiants incorrects.");
                    return;
                }
                userId = q.value(0).toInt();
                nom = q.value(1).toString();
                role = q.value(2).toString();
                if (role == "admin")
                    utilisateur = std::make_unique<Administrateur>();
                else if (role == "bibliothecaire")
                    utilisateur = std::make_unique<Bibliothecaire>();
                else if (role == "adherent")
                    utilisateur = std::make_unique<Adherent>();
                else {
                    error("Rôle inconnu.");
                    return;
                }
                dashboard();
            } catch (const QString &e) {
                error(e);
            }
        });
        button("Inscription adhérent", row, [=] { accountForm(false); });
        layout->addStretch();
    }
    bool validEmail(const QString &address) {
        static const QRegularExpression pattern(R"(^[^@\s]+@[^@\s]+$)");
        return address.size() <= 190 && pattern.match(address).hasMatch();
    }
    void accountForm(bool librarian) {
        if (librarian && (!utilisateur || !utilisateur->gereMembres()))
            return;
        clearPage();
        heading(librarian ? "Ajouter un bibliothécaire" : "Inscription adhérent");
        auto form = new QFormLayout;
        layout->addLayout(form);
        auto name = field(form, "Nom complet");
        name->setMaxLength(150);
        auto email = field(form, "Email");
        auto pass = field(form, "Mot de passe", true);
        auto row = new QHBoxLayout;
        layout->addLayout(row);
        button("Créer le compte", row, [=] {
            if (name->text().trimmed().isEmpty() || !validEmail(email->text().trimmed()) ||
                pass->text().size() < 8) {
                error("Renseignez le nom, un email et un mot de passe de 8 caractères minimum.");
                return;
            }
            try {
                query("INSERT INTO users(nom,email,password_hash,role) VALUES(?,?,?,?)",
                      {name->text().trimmed(), email->text().trimmed(), passwordHash(pass->text()),
                       librarian ? "bibliothecaire" : "adherent"});
                if (librarian) {
                    members();
                    return;
                }
                QMessageBox::information(
                    this, "Inscription",
                    "Compte créé. Connectez-vous avec votre email et votre mot de passe.");
                login();
            } catch (const QString &e) {
                error(e);
            }
        });
        button("Retour", row, [=] {
            if (librarian)
                members();
            else
                login();
        });
        layout->addStretch();
    }
    QTableWidget *table(const QString &sql, const QVariantList &args = {}) {
        auto t = new QTableWidget;
        t->setAlternatingRowColors(true);
        t->setSelectionBehavior(QAbstractItemView::SelectRows);
        t->setSelectionMode(QAbstractItemView::SingleSelection);
        t->setEditTriggers(QAbstractItemView::NoEditTriggers);
        layout->addWidget(t);
        try {
            auto q = query(sql, args);
            int n = q.record().count();
            t->setColumnCount(n);
            for (int i = 0; i < n; i++)
                t->setHorizontalHeaderItem(i, new QTableWidgetItem(q.record().fieldName(i)));
            while (q.next()) {
                int r = t->rowCount();
                t->insertRow(r);
                for (int i = 0; i < n; i++)
                    t->setItem(r, i, new QTableWidgetItem(q.value(i).toString()));
            }
            auto header = t->horizontalHeader();
            header->setSectionResizeMode(QHeaderView::Stretch);
            header->setMinimumSectionSize(95);
            for (int i = 0; i < n; ++i) {
                auto label = t->horizontalHeaderItem(i)->text();
                if (label == "Début" || label == "Fin")
                    header->setSectionResizeMode(i, QHeaderView::ResizeToContents);
            }
        } catch (const QString &e) {
            error(e);
        }
        return t;
    }
    int selectedId(QTableWidget *t) {
        int row = t->currentRow();
        return row < 0 || !t->item(row, 0) ? 0 : t->item(row, 0)->text().toInt();
    }
    QHBoxLayout *page(const QString &title) {
        clearPage();
        heading(title);
        auto row = new QHBoxLayout;
        layout->addLayout(row);
        return row;
    }
    void dashboard() {
        auto row = page("Bonjour " + nom);
        layout->addWidget(new QLabel("Espace " + role + " · Choisissez une rubrique"));
        button("Livres", row, [=] { books(); });
        button("Séances", row, [=] { sessions(); });
        if (utilisateur->reservePlaces())
            button("Mes réservations", row, [=] { reservations(); });
        if (utilisateur->gereMembres())
            button("Membres", row, [=] { members(); });
        button("Déconnexion", row, [=] { login(); });
        layout->addStretch();
    }
    void books(QString bookFilter = {}) {
        auto row = page("Catalogue des livres");
        auto search = new QLineEdit;
        search->setText(bookFilter);
        search->setPlaceholderText("Titre ou auteur");
        row->addWidget(search);
        auto runSearch = [=] { books(search->text().trimmed()); };
        connect(search, &QLineEdit::returnPressed, this, runSearch);
        button("Rechercher", row, runSearch);
        if (!bookFilter.isEmpty())
            button("Tout afficher", row, [=] { books(); });
        button("Retour", row, [=] { dashboard(); });
        if (utilisateur && utilisateur->gereCatalogue())
            button("Ajouter", row, [=] { addBook(); });
        auto t =
            table("SELECT id AS ID,titre AS Titre,auteur AS Auteur,genre AS Genre,annee AS Annee,exemplaires "
                  "AS Exemplaires FROM livres WHERE titre LIKE ? OR auteur LIKE ? ORDER BY titre",
                  {"%" + bookFilter + "%", "%" + bookFilter + "%"});
        if (utilisateur && utilisateur->gereCatalogue()) {
            auto actions = new QHBoxLayout;
            layout->addLayout(actions);
            button("Supprimer le livre", actions, [=] {
                int id = selectedId(t);
                if (!id) {
                    error("Sélectionnez un livre.");
                    return;
                }
                if (QMessageBox::question(this, "Suppression", "Supprimer ce livre ?") != QMessageBox::Yes)
                    return;
                try {
                    query("DELETE FROM livres WHERE id=?", {id});
                    books();
                } catch (const QString &) {
                    error("Ce livre est lié à une séance ou ne peut pas être supprimé.");
                }
            });
        }
    }
    void addBook() {
        auto row = page("Ajouter un livre");
        auto form = new QFormLayout;
        layout->addLayout(form);
        auto title = field(form, "Titre");
        title->setMaxLength(200);
        auto author = field(form, "Auteur");
        auto genre = field(form, "Genre");
        author->setMaxLength(150);
        genre->setMaxLength(100);
        auto year = new QSpinBox;
        year->setRange(1, 2100);
        year->setValue(2026);
        form->addRow("Année", year);
        auto count = new QSpinBox;
        count->setRange(1, 10000);
        form->addRow("Exemplaires", count);
        button("Enregistrer", row, [=] {
            if (title->text().trimmed().isEmpty() || author->text().trimmed().isEmpty()) {
                error("Titre et auteur obligatoires.");
                return;
            }
            try {
                query("INSERT INTO livres(titre,auteur,genre,annee,exemplaires) VALUES(?,?,?,?,?)",
                      {title->text().trimmed(), author->text().trimmed(), genre->text().trimmed(),
                       year->value(), count->value()});
                books();
            } catch (const QString &e) {
                error(e);
            }
        });
        button("Retour", row, [=] { books(); });
        layout->addStretch();
    }
    void sessions() {
        auto row = page("Séances de lecture et débats");
        button("Retour", row, [=] { dashboard(); });
        if (utilisateur->gereCatalogue())
            button("Créer une séance", row, [=] { createSession(); });
        auto t = table("SELECT s.id AS ID,s.titre AS Titre,s.type AS Type,l.titre AS Livre,r.nom AS "
                       "Salle,DATE_FORMAT(s.debut,'%d/%m/%Y %H:%i') AS Début,DATE_FORMAT(s.fin,'%d/%m/%Y "
                       "%H:%i') AS Fin,r.capacite AS Capacite,(SELECT COUNT(*) FROM reservations v WHERE "
                       "v.seance_id=s.id) AS Inscrits FROM seances s JOIN livres l ON l.id=s.livre_id JOIN "
                       "salles r ON r.id=s.salle_id ORDER BY s.debut");
        auto actions = new QHBoxLayout;
        layout->addLayout(actions);
        if (utilisateur->reservePlaces())
            button("Réserver", actions, [=] {
                int id = selectedId(t);
                if (!id) {
                    error("Sélectionnez une séance.");
                    return;
                }
                reserve(id);
            });
        else
            button("Supprimer la séance", actions, [=] {
                int id = selectedId(t);
                if (!id) {
                    error("Sélectionnez une séance.");
                    return;
                }
                if (QMessageBox::question(this, "Suppression", "Supprimer la séance et ses réservations ?") !=
                    QMessageBox::Yes)
                    return;
                try {
                    query("DELETE FROM seances WHERE id=?", {id});
                    sessions();
                } catch (const QString &e) {
                    error(e);
                }
            });
    }
    void createSession() {
        auto row = page("Créer une séance");
        auto form = new QFormLayout;
        layout->addLayout(form);
        auto title = field(form, "Titre");
        title->setMaxLength(200);
        auto type = new QComboBox;
        type->addItems({"Lecture", "Debat"});
        form->addRow("Type", type);
        auto book = new QComboBox;
        auto room = new QComboBox;
        try {
            auto b = query("SELECT id,titre FROM livres ORDER BY titre");
            while (b.next())
                book->addItem(b.value(1).toString(), b.value(0));
            auto r = query("SELECT id,nom,capacite FROM salles ORDER BY id");
            while (r.next())
                room->addItem(r.value(1).toString() + " (" + r.value(2).toString() + ")", r.value(0));
        } catch (const QString &e) {
            error(e);
        }
        form->addRow("Livre", book);
        form->addRow("Salle", room);
        auto tomorrow = QDateTime::currentDateTime().addDays(1);
        tomorrow.setTime(QTime(tomorrow.time().hour(), tomorrow.time().minute()));
        auto start = new QDateTimeEdit(tomorrow);
        auto end = new QDateTimeEdit(start->dateTime().addSecs(3600));
        start->setCalendarPopup(true);
        end->setCalendarPopup(true);
        start->setDisplayFormat("dd/MM/yyyy HH:mm");
        end->setDisplayFormat("dd/MM/yyyy HH:mm");
        form->addRow("Début", start);
        form->addRow("Fin", end);
        button("Créer", row, [=] {
            if (title->text().trimmed().isEmpty() || book->currentIndex() < 0 || room->currentIndex() < 0 ||
                end->dateTime() <= start->dateTime()) {
                error("Vérifiez le titre, le livre et les horaires.");
                return;
            }
            QString a = start->dateTime().toString("yyyy-MM-dd HH:mm:ss"),
                    b = end->dateTime().toString("yyyy-MM-dd HH:mm:ss");
            try {
                if (!db.transaction())
                    throw db.lastError().text();
                auto lock = query("SELECT id FROM salles WHERE id=? FOR UPDATE", {room->currentData()});
                if (!lock.next())
                    throw QString("Salle introuvable.");
                lock.finish();
                auto clockCheck = query("SELECT CAST(? AS DATETIME) > NOW()", {a});
                if (!clockCheck.next() || !clockCheck.value(0).toBool())
                    throw QString("Le début doit être dans le futur.");
                clockCheck.finish();
                auto conflict = query("SELECT id FROM seances WHERE salle_id=? AND debut<? AND fin>? LIMIT 1",
                                      {room->currentData(), b, a});
                if (conflict.next()) {
                    conflict.finish();
                    db.rollback();
                    error("Cette salle est déjà occupée sur ce créneau.");
                    return;
                }
                conflict.finish();
                query("INSERT INTO seances(titre,type,livre_id,salle_id,debut,fin) VALUES(?,?,?,?,?,?)",
                      {title->text().trimmed(), type->currentText(), book->currentData(), room->currentData(),
                       a, b});
                if (!db.commit())
                    throw db.lastError().text();
                sessions();
            } catch (const QString &e) {
                db.rollback();
                error(e);
            }
        });
        button("Retour", row, [=] { sessions(); });
        layout->addStretch();
    }
    void reserve(int id) {
        try {
            if (!db.transaction())
                throw db.lastError().text();
            auto s = query(
                "SELECT r.capacite FROM seances s JOIN salles r ON r.id=s.salle_id WHERE s.id=? FOR UPDATE",
                {id});
            if (!s.next()) {
                s.finish();
                db.rollback();
                error("Séance introuvable.");
                return;
            }
            int cap = s.value(0).toInt();
            s.finish();
            auto status = query("SELECT debut <= NOW() FROM seances WHERE id=?", {id});
            if (!status.next() || status.value(0).toBool())
                throw QString("Séance déjà commencée.");
            status.finish();
            auto count =
                query("SELECT COUNT(*),SUM(user_id=?) FROM reservations WHERE seance_id=?", {userId, id});
            if (!count.next())
                throw QString("Comptage impossible.");
            int total = count.value(0).toInt(), mine = count.value(1).toInt();
            count.finish();
            if (mine || total >= cap) {
                db.rollback();
                error(mine ? "Déjà réservé." : "Salle complète.");
                return;
            }
            query("INSERT INTO reservations(seance_id,user_id) VALUES(?,?)", {id, userId});
            if (!db.commit())
                throw db.lastError().text();
            QMessageBox::information(this, "Réservation", "Place réservée.");
            sessions();
        } catch (const QString &e) {
            db.rollback();
            error(e);
        }
    }
    void reservations() {
        auto row = page("Mes réservations");
        button("Retour", row, [=] { dashboard(); });
        auto t = table("SELECT v.id AS ID,s.titre AS Seance,DATE_FORMAT(s.debut,'%d/%m/%Y %H:%i') AS "
                       "Début,r.nom AS Salle FROM reservations v JOIN seances s ON s.id=v.seance_id JOIN "
                       "salles r ON r.id=s.salle_id WHERE v.user_id=? ORDER BY s.debut",
                       {userId});
        auto actions = new QHBoxLayout;
        layout->addLayout(actions);
        button("Annuler", actions, [=] {
            int id = selectedId(t);
            if (!id) {
                error("Sélectionnez une réservation.");
                return;
            }
            try {
                auto q = query("DELETE v FROM reservations v JOIN seances s ON s.id=v.seance_id WHERE v.id=? "
                               "AND v.user_id=? AND s.debut>NOW()",
                               {id, userId});
                if (q.numRowsAffected() == 0)
                    error("Annulation impossible après le début.");
                reservations();
            } catch (const QString &e) {
                error(e);
            }
        });
    }
    void members() {
        auto row = page("Membres");
        button("Retour", row, [=] { dashboard(); });
        button("Ajouter un bibliothécaire", row, [=] { accountForm(true); });
        auto t = table("SELECT id AS ID,nom AS Nom,email AS Email,role AS Role FROM users ORDER BY nom");
        auto actions = new QHBoxLayout;
        layout->addLayout(actions);
        button("Modifier les accès d’un adhérent", actions, [=] {
            int id = selectedId(t);
            if (!id || !t->item(t->currentRow(), 3) || t->item(t->currentRow(), 3)->text() != "adherent") {
                error("Sélectionnez un adhérent.");
                return;
            }
            editMemberAccess(id);
        });
    }
    void editMemberAccess(int id) {
        auto row = page("Modifier les accès de l’adhérent");
        auto form = new QFormLayout;
        layout->addLayout(form);
        auto email = field(form, "Identifiant (email)");
        auto pass = field(form, "Nouveau mot de passe", true);
        auto confirm = field(form, "Confirmer le mot de passe", true);
        try {
            auto q = query("SELECT email FROM users WHERE id=? AND role='adherent'", {id});
            if (!q.next()) {
                q.finish();
                error("Adhérent introuvable.");
                members();
                return;
            }
            email->setText(q.value(0).toString());
            q.finish();
        } catch (const QString &e) {
            error(e);
            members();
            return;
        }
        pass->setPlaceholderText("Laisser vide pour conserver le mot de passe");
        button("Enregistrer", row, [=] {
            QString address = email->text().trimmed();
            if (!validEmail(address) || (!pass->text().isEmpty() && pass->text().size() < 8) ||
                pass->text() != confirm->text()) {
                error("Vérifiez l’email et la confirmation du mot de passe (8 caractères minimum).");
                return;
            }
            try {
                auto duplicate = query("SELECT id FROM users WHERE email=? AND id<>?", {address, id});
                bool exists = duplicate.next();
                duplicate.finish();
                if (exists) {
                    error("Cet identifiant est déjà utilisé.");
                    return;
                }
                if (pass->text().isEmpty())
                    query("UPDATE users SET email=? WHERE id=? AND role='adherent'", {address, id});
                else
                    query("UPDATE users SET email=?,password_hash=? WHERE id=? AND role='adherent'",
                          {address, passwordHash(pass->text()), id});
                QMessageBox::information(this, "Adhérent", "Accès mis à jour.");
                members();
            } catch (const QString &e) {
                error(e);
            }
        });
        button("Retour", row, [=] { members(); });
        layout->addStretch();
    }

  public:
    ClubWindow() {
        setWindowTitle("Club de lecture");
        resize(1180, 760);
        setStyleSheet(style);
        db = QSqlDatabase::addDatabase("QMYSQL");
        db.setHostName(qEnvironmentVariable("CLUB_DB_HOST", "127.0.0.1"));
        db.setPort(qEnvironmentVariableIntValue("CLUB_DB_PORT") ? qEnvironmentVariableIntValue("CLUB_DB_PORT")
                                                                : 3306);
        db.setDatabaseName("club_lecture");
        db.setUserName(qEnvironmentVariable("CLUB_DB_USER", "club_app"));
        db.setPassword(qEnvironmentVariable("CLUB_DB_PASSWORD"));
        if (!db.open()) {
            clearPage();
            heading("Connexion à MySQL impossible");
            layout->addWidget(new QLabel(db.lastError().text()));
            layout->addWidget(
                new QLabel("Configurez CLUB_DB_USER et CLUB_DB_PASSWORD puis relancez l'application."));
            return;
        }
        QString email = qEnvironmentVariable("CLUB_BOOTSTRAP_EMAIL").trimmed();
        QString password = qEnvironmentVariable("CLUB_BOOTSTRAP_PASSWORD");
        qunsetenv("CLUB_BOOTSTRAP_PASSWORD");
        if (!email.isEmpty() || !password.isEmpty()) {
            try {
                auto q = query("SELECT id FROM users WHERE role='admin' LIMIT 1");
                bool exists = q.next();
                q.finish();
                if (!exists) {
                    if (!validEmail(email) || password.size() < 8)
                        throw QString("Vérifiez les identifiants initiaux.");
                    query("INSERT INTO users(nom,email,password_hash,role) "
                          "VALUES('Administrateur',?,?,'admin')",
                          {email, passwordHash(password)});
                    QMessageBox::information(this, "Initialisation", "Compte administrateur créé.");
                }
            } catch (const QString &e) {
                error(e);
            }
        }
        login();
    }
};
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    ClubWindow window;
    window.show();
    return app.exec();
}
