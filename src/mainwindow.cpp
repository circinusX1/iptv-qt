#include "mainwindow.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QTextStream>
#include <QMessageBox>
#include <QApplication>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QUrl>
#include <QCoreApplication>
#include <QTimer>
#include <QDesktopServices>
#ifdef HAVE_WEBENGINE
#include <QWebEngineView>
#include <QWebEngineSettings>
#endif

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    QString exeDir = QCoreApplication::applicationDirPath();
    QString cwd = QDir::currentPath();

    // Candidate locations for streams/ and data/
    QStringList bases = {
        exeDir,
        cwd,
        exeDir + "/..",
        exeDir + "/../..",
        cwd + "/.."
    };

    streamsDir.clear();
    dataDir.clear();
    playDir = exeDir + "/play";

    for (const QString &base : bases) {
        QString s = QDir::cleanPath(base + "/streams");
        QString d = QDir::cleanPath(base + "/data");
        if (streamsDir.isEmpty() && QDir(s).exists()) streamsDir = s;
        if (dataDir.isEmpty() && QDir(d).exists()) dataDir = d;
        if (!streamsDir.isEmpty() && !dataDir.isEmpty()) break;
    }

    // Fallbacks
    if (streamsDir.isEmpty()) streamsDir = QDir::cleanPath(exeDir + "/streams");
    if (dataDir.isEmpty()) dataDir = QDir::cleanPath(exeDir + "/data");
    if (!QDir(playDir).exists()) playDir = QDir::cleanPath(cwd + "/play");

    QDir().mkpath(playDir);

    setupUi();
    loadGenres();
    loadCountries();
    loadPlaylists();

    // Auto-load first playlist if available
    if (playlistList->count() > 0) {
        playlistList->setCurrentRow(0);
    }

    if (allPlaylists.isEmpty()) {
        updateStatus("No playlists found. Put .m3u files in streams/ or ensure data/cool-tv-channels.csv exists. Searched: " + streamsDir);
    } else {
        updateStatus(QString("Ready — %1 playlist(s). Double-click to load.").arg(allPlaylists.size()));
    }
    initCast();
}

MainWindow::~MainWindow()
{
    if (mediaPlayer) {
        mediaPlayer->stop();
    }
}

void MainWindow::setupUi()
{
    setWindowTitle("IPTV Stream Browser (Qt)");
    resize(1400, 900);

    auto *central = new QWidget;
    setCentralWidget(central);
    auto *mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Top bar
    auto *topBar = new QWidget;
    topBar->setFixedHeight(48);
    topBar->setStyleSheet("background: #161d27;");
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(8, 4, 8, 4);

    stopBtn = new QPushButton("STOP");
    stopBtn->setStyleSheet("QPushButton { background: #dc3545; color: white; font-weight: bold; padding: 6px 16px; }");
    connect(stopBtn, &QPushButton::clicked, this, &MainWindow::onStopClicked);
    topLayout->addWidget(stopBtn);

    sndCheck = new QCheckBox("SND");
    sndCheck->setStyleSheet("QCheckBox { color: #ffc107; }");
    sndCheck->setToolTip("Audio device toggle (headphones vs HDMI) - for system command only");
    topLayout->addWidget(sndCheck);

    // Chromecast status
    findCastBtn = new QPushButton("Cast");
    findCastBtn->setStyleSheet("QPushButton { background: #0dcaf0; color: black; font-weight: bold; padding: 4px 12px; }");
    findCastBtn->setToolTip("Discover / connect Chromecast");
    connect(findCastBtn, &QPushButton::clicked, this, [this]() {
        initCast();
        updateStatus("Cast helper initializing...");
    });
    topLayout->addWidget(findCastBtn);

    castStatusLabel = new QLabel("Cast: idle");
    castStatusLabel->setStyleSheet("color: #9aa8b7; margin-left: 6px;");
    topLayout->addWidget(castStatusLabel);

    topLayout->addStretch();

    statusLine = new QLabel("Ready");
    statusLine->setStyleSheet("color: #9aa8b7;");
    topLayout->addWidget(statusLine);

    mainLayout->addWidget(topBar);

    // Alert
    alertLabel = new QLabel;
    alertLabel->setVisible(false);
    alertLabel->setStyleSheet("padding: 8px; background: #1d3a28; color: #c9dbf0;");
    mainLayout->addWidget(alertLabel);

    // Splitter
    auto *splitter = new QSplitter(Qt::Vertical);
    mainLayout->addWidget(splitter, 1);

    // Top pane: playlists + channels
    auto *topPane = new QWidget;
    auto *topPaneLayout = new QHBoxLayout(topPane);
    topPaneLayout->setContentsMargins(4, 4, 4, 4);

    // Left: playlist sidebar
    auto *sidebar = new QWidget;
    sidebar->setFixedWidth(320);
    auto *sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(4, 4, 4, 4);

    auto *sideHeader = new QHBoxLayout;
    sideHeader->addWidget(new QLabel("<b>Countries / Playlists</b>"));
    auto *resetBtn = new QPushButton("Reset");
    resetBtn->setFlat(true);
    connect(resetBtn, &QPushButton::clicked, this, &MainWindow::onResetCountries);
    sideHeader->addWidget(resetBtn);
    sideLayout->addLayout(sideHeader);

    countryFilter = new QLineEdit;
    countryFilter->setPlaceholderText("Filter countries...");
    connect(countryFilter, &QLineEdit::textChanged, this, &MainWindow::onCountryFilterChanged);
    sideLayout->addWidget(countryFilter);

    // Global channel search (across all countries)
    auto *searchRow = new QHBoxLayout;
    globalChannelSearch = new QLineEdit;
    globalChannelSearch->setPlaceholderText("Search channel (min 3 chars, * wildcard)...");
    connect(globalChannelSearch, &QLineEdit::textChanged, this, &MainWindow::onGlobalSearchTextChanged);
    connect(globalChannelSearch, &QLineEdit::returnPressed, this, &MainWindow::onGlobalChannelSearch);
    searchRow->addWidget(globalChannelSearch);

    globalSearchBtn = new QPushButton("Search");
    globalSearchBtn->setEnabled(false);
    globalSearchBtn->setToolTip("Search channel name across all countries");
    connect(globalSearchBtn, &QPushButton::clicked, this, &MainWindow::onGlobalChannelSearch);
    searchRow->addWidget(globalSearchBtn);
    sideLayout->addLayout(searchRow);

    playlistList = new QListWidget;
    playlistList->setAlternatingRowColors(false);
    connect(playlistList, &QListWidget::itemDoubleClicked, this, &MainWindow::onPlaylistDoubleClicked);
    sideLayout->addWidget(playlistList);

    topPaneLayout->addWidget(sidebar);

    // Right: channels table
    auto *tableArea = new QWidget;
    auto *tableLayout = new QVBoxLayout(tableArea);
    tableLayout->setContentsMargins(4, 4, 4, 4);

    channelFilter = new QLineEdit;
    channelFilter->setPlaceholderText("Filter channel by name, genre, or URL...");
    connect(channelFilter, &QLineEdit::textChanged, this, &MainWindow::onChannelFilterChanged);
    tableLayout->addWidget(channelFilter);

    channelsTable = new QTableWidget;
    channelsTable->setColumnCount(4);
    channelsTable->setHorizontalHeaderLabels({"Channel", "Genre", "Stream", "Actions"});
    channelsTable->horizontalHeader()->setStretchLastSection(true);
    channelsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    channelsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    channelsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    channelsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    channelsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    channelsTable->verticalHeader()->setVisible(false);
    connect(channelsTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int /*col*/) {
        auto *nameItem = channelsTable->item(row, 0);
        if (!nameItem) return;
        QString url = nameItem->data(Qt::UserRole).toString();
        QString name = nameItem->text();
        if (!url.isEmpty()) {
            playStream(url, name);
        }
    });
    tableLayout->addWidget(channelsTable);

    topPaneLayout->addWidget(tableArea, 1);

    splitter->addWidget(topPane);

    // Bottom pane: player
    auto *bottomPane = new QWidget;
    auto *bottomLayout = new QVBoxLayout(bottomPane);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(0);

    playerCmd = new QTextEdit;
    playerCmd->setReadOnly(true);
    playerCmd->setMaximumHeight(40);
    playerCmd->setPlaceholderText("System command for external player...");
    playerCmd->setStyleSheet("background: #0f1419; color: #aaa; font-family: monospace; font-size: 11px;");
    bottomLayout->addWidget(playerCmd);

    videoWidget = new QVideoWidget;
    videoWidget->setMinimumHeight(200);
    videoWidget->setStyleSheet("background: black;");
    bottomLayout->addWidget(videoWidget, 1);

    auto *playerBar = new QWidget;
    playerBar->setFixedHeight(36);
    playerBar->setStyleSheet("background: #161d27;");
    auto *barLayout = new QHBoxLayout(playerBar);
    barLayout->setContentsMargins(8, 2, 8, 2);

    auto *playerStopBtn = new QPushButton("■ Stop");
    playerStopBtn->setStyleSheet(
        "QPushButton { background: #dc3545; color: white; font-weight: bold; "
        "padding: 2px 12px; border: none; border-radius: 4px; }"
        "QPushButton:hover { background: #bb2d3b; }"
    );
    playerStopBtn->setToolTip("Stop playback");
    connect(playerStopBtn, &QPushButton::clicked, this, &MainWindow::onStopClicked);
    barLayout->addWidget(playerStopBtn);

    auto *fullScreenBtn = new QPushButton("⛶ Full Screen");
    fullScreenBtn->setStyleSheet(
        "QPushButton { background: #0d6efd; color: white; font-weight: bold; "
        "padding: 2px 12px; border: none; border-radius: 4px; }"
        "QPushButton:hover { background: #0b5ed7; }"
    );
    fullScreenBtn->setToolTip("Play video in full screen (Esc to exit)");
    connect(fullScreenBtn, &QPushButton::clicked, this, [this]() {
        if (videoWidget) {
            videoWidget->setFullScreen(true);
        }
    });
    barLayout->addWidget(fullScreenBtn);

    playerTitle = new QLabel("Local Embedded Player");
    playerTitle->setStyleSheet("color: #9aa8b7;");
    barLayout->addWidget(playerTitle);

    barLayout->addStretch();

    playerStatus = new QLabel("Idle");
    playerStatus->setStyleSheet("background: #6c757d; color: white; padding: 2px 8px; border-radius: 4px;");
    barLayout->addWidget(playerStatus);

    bottomLayout->addWidget(playerBar);

    splitter->addWidget(bottomPane);
    splitter->setSizes({500, 400});

    // Media player
    mediaPlayer = new QMediaPlayer(this);
    audioOutput = new QAudioOutput(this);
    mediaPlayer->setAudioOutput(audioOutput);
    mediaPlayer->setVideoOutput(videoWidget);

    connect(mediaPlayer, &QMediaPlayer::mediaStatusChanged, this, &MainWindow::onMediaStatusChanged);
    connect(mediaPlayer, &QMediaPlayer::errorOccurred, this, &MainWindow::onPlayerError);

    setStyleSheet(R"(
        QMainWindow, QWidget { background: #0f1419; color: #e7ecf1; }
        QListWidget, QTableWidget, QLineEdit, QTextEdit {
            background: #0f1419; color: #e7ecf1; border: 1px solid #3a4656;
        }
        QHeaderView::section { background: #161d27; color: #e7ecf1; padding: 4px; border: none; }
        QTableWidget::item:selected { background: #1d3a28; }
    )");
}

void MainWindow::loadPlaylists()
{
    allPlaylists.clear();

    // Load M3U playlists from streams/
    QDir dir(streamsDir);
    if (dir.exists()) {
        QStringList filters;
        filters << "*.m3u" << "*.m3u8" << "*.M3U" << "*.M3U8";
        auto files = dir.entryList(filters, QDir::Files, QDir::Name);

        for (const QString &f : files) {
            PlaylistInfo info;
            info.file = f;
            QString code = QFileInfo(f).baseName().toLower();
            info.countryName = code;

            if (countries.contains(code)) {
                const auto &c = countries[code];
                info.display = c.flag + " " + c.name;
                info.countryName = c.name.toLower();
            } else {
                info.display = "🏳️ " + code.toUpper();
            }
            allPlaylists.append(info);
        }
    }

    // Always try cool_tv from data/
    QStringList coolCandidates = {
        dataDir + "/cool-tv-channels.csv",
        dataDir + "/cool_tv_channels.csv",
        QDir::currentPath() + "/data/cool-tv-channels.csv",
        QCoreApplication::applicationDirPath() + "/data/cool-tv-channels.csv"
    };
    bool coolFound = false;
    for (const QString &c : coolCandidates) {
        if (QFile::exists(c)) {
            coolFound = true;
            break;
        }
    }
    if (coolFound) {
        PlaylistInfo cool;
        cool.file = "cool_tv";
        cool.display = "📺 Cool TV Channels";
        cool.countryName = "cool tv";
        allPlaylists.append(cool);
    }

    populatePlaylistList(allPlaylists);

    if (allPlaylists.isEmpty()) {
        updateStatus("No playlists found. Create a streams/ folder with .m3u files next to the executable, or place cool-tv-channels.csv in data/.");
    }
}

void MainWindow::populatePlaylistList(const QVector<PlaylistInfo> &list)
{
    playlistList->clear();
    for (const auto &p : list) {
        auto *item = new QListWidgetItem(p.display);
        item->setData(Qt::UserRole, p.file);
        playlistList->addItem(item);
    }
}

void MainWindow::onCountryFilterChanged(const QString &text)
{
    QString q = text.trimmed().toLower();
    if (q.isEmpty()) {
        populatePlaylistList(allPlaylists);
        return;
    }
    QVector<PlaylistInfo> filtered;
    for (const auto &p : allPlaylists) {
        if (p.countryName.contains(q) || p.display.toLower().contains(q) || p.file.toLower().contains(q)) {
            filtered.append(p);
        }
    }
    populatePlaylistList(filtered);
}

void MainWindow::onResetCountries()
{
    countryFilter->clear();
    populatePlaylistList(allPlaylists);
    updateStatus("Country list reset.");
}

void MainWindow::onGlobalSearchTextChanged(const QString &text)
{
    globalSearchBtn->setEnabled(text.trimmed().length() >= 3);
}

void MainWindow::onGlobalChannelSearch()
{
    QString q = globalChannelSearch->text().trimmed();
    if (q.length() < 3) return;
    searchAllChannels(q);
}

bool MainWindow::channelMatches(const Channel &ch, const QString &query, const QRegularExpression *wildcardRe) const
{
    if (wildcardRe) {
        return wildcardRe->match(ch.name).hasMatch() ||
               wildcardRe->match(ch.genre).hasMatch() ||
               wildcardRe->match(ch.url).hasMatch();
    }
    QString lq = query.toLower();
    return ch.name.toLower().contains(lq) ||
           ch.genre.toLower().contains(lq) ||
           ch.url.toLower().contains(lq);
}

void MainWindow::searchAllChannels(const QString &query)
{
    updateStatus("Searching all countries for: " + query + " ...");
    QApplication::processEvents();

    QRegularExpression *re = nullptr;
    QRegularExpression wildcardRe;
    if (query.contains('*') || query.contains('?')) {
        QString pattern = QRegularExpression::escape(query);
        pattern.replace("\\*", ".*");
        pattern.replace("\\?", ".");
        wildcardRe = QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption);
        re = &wildcardRe;
    }

    QVector<Channel> results;

    // Search all M3U files
    QDir dir(streamsDir);
    if (dir.exists()) {
        QStringList filters{"*.m3u", "*.m3u8", "*.M3U", "*.M3U8"};
        for (const QString &f : dir.entryList(filters, QDir::Files)) {
            QString code = QFileInfo(f).baseName().toLower();
            QString countryLabel = code.toUpper();
            if (countries.contains(code)) {
                countryLabel = countries[code].flag + " " + countries[code].name;
            }
            auto channels = parseM3u(streamsDir + "/" + f);
            for (auto &ch : channels) {
                if (channelMatches(ch, query, re)) {
                    // Prefix name with country for clarity
                    ch.name = "[" + countryLabel + "] " + ch.name;
                    results.append(ch);
                }
            }
        }
    }

    // Search cool_tv if present
    QStringList coolCandidates = {
        dataDir + "/cool-tv-channels.csv",
        dataDir + "/cool_tv_channels.csv"
    };
    for (const QString &csv : coolCandidates) {
        if (QFile::exists(csv)) {
            auto channels = parseCoolTvCsv(csv);
            for (auto &ch : channels) {
                if (channelMatches(ch, query, re)) {
                    ch.name = "[📺 Cool TV] " + ch.name;
                    results.append(ch);
                }
            }
            break;
        }
    }

    allChannels = results;
    renderChannels(allChannels, "");
    channelFilter->clear();
    updateStatus(QString("Found %1 matching channel(s) for \"%2\"").arg(results.size()).arg(query));
}

void MainWindow::onPlaylistDoubleClicked(QListWidgetItem *item)
{
    if (!item) return;
    QString file = item->data(Qt::UserRole).toString();
    if (!file.isEmpty()) {
        loadChannels(file);
    }
}

void MainWindow::loadChannels(const QString &fileName)
{
    allChannels.clear();
    channelsTable->setRowCount(0);

    if (fileName == "cool_tv") {
        QStringList candidates = {
            dataDir + "/cool-tv-channels.csv",
            dataDir + "/cool_tv_channels.csv",
            QDir::currentPath() + "/data/cool-tv-channels.csv",
            QCoreApplication::applicationDirPath() + "/data/cool-tv-channels.csv"
        };
        QString csv;
        for (const QString &c : candidates) {
            if (QFile::exists(c)) { csv = c; break; }
        }
        if (csv.isEmpty()) {
            updateStatus("cool-tv-channels.csv not found in data/");
            return;
        }
        allChannels = parseCoolTvCsv(csv);
    } else {
        QString path = streamsDir + "/" + fileName;
        allChannels = parseM3u(path);
    }

    renderChannels(allChannels, channelFilter->text().toLower());
    updateStatus(QString("Loaded %1 channels from %2").arg(allChannels.size()).arg(fileName));
}

QVector<Channel> MainWindow::parseM3u(const QString &path)
{
    QVector<Channel> channels;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        updateStatus("Cannot open " + path);
        return channels;
    }

    QTextStream in(&file);
    Channel pending;
    bool hasPending = false;

    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty()) continue;

        if (line.startsWith("#EXTINF:", Qt::CaseInsensitive)) {
            pending = Channel();
            // Extract name after last comma
            int comma = line.lastIndexOf(',');
            if (comma != -1) {
                pending.name = line.mid(comma + 1).trimmed();
            }
            // tvg-id
            static QRegularExpression tvgRe(R"re(tvg-id="([^"]*)")re", QRegularExpression::CaseInsensitiveOption);
            auto m = tvgRe.match(line);
            if (m.hasMatch()) pending.tvgId = m.captured(1);
            // group-title
            static QRegularExpression groupRe(R"re(group-title="([^"]*)")re", QRegularExpression::CaseInsensitiveOption);
            m = groupRe.match(line);
            if (m.hasMatch()) pending.group = m.captured(1);
            hasPending = true;
            continue;
        }

        if (line.startsWith('#')) continue;

        if (hasPending && (line.startsWith("http://") || line.startsWith("https://"))) {
            pending.url = line;
            pending.genre = lookupGenre(pending);
            if (pending.genre.isEmpty()) pending.genre = pending.group;
            if (pending.name.isEmpty()) pending.name = "Unnamed";
            channels.append(pending);
            hasPending = false;
        }
    }

    // Sort by genre then name
    std::sort(channels.begin(), channels.end(), [](const Channel &a, const Channel &b) {
        int g = QString::compare(a.genre, b.genre, Qt::CaseInsensitive);
        if (g != 0) return g < 0;
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });

    return channels;
}

QVector<Channel> MainWindow::parseCoolTvCsv(const QString &path)
{
    QVector<Channel> channels;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return channels;

    QTextStream in(&file);
    bool first = true;
    while (!in.atEnd()) {
        QString line = in.readLine();
        if (first) { first = false; continue; } // skip header roughly
        auto parts = line.split(',');
        if (parts.size() < 3) continue;
        QString name = parts[0].trimmed().remove('"');
        QString genre = parts.size() > 1 ? parts[1].trimmed().remove('"') : "";
        // Take first valid URL from remaining
        for (int i = 2; i < parts.size(); ++i) {
            QString url = parts[i].trimmed().remove('"');
            if (url.startsWith("http")) {
                Channel ch;
                ch.name = name;
                ch.genre = genre;
                ch.url = url;
                channels.append(ch);
            }
        }
    }
    return channels;
}

void MainWindow::loadGenres()
{
    QString csv = dataDir + "/channels.csv";
    if (!QFile::exists(csv)) csv = dataDir + "/data/channels.csv";
    if (!QFile::exists(csv)) return;

    QFile file(csv);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QTextStream in(&file);
    bool header = true;
    int idIdx = 0, nameIdx = 1, catIdx = -1;
    while (!in.atEnd()) {
        QString line = in.readLine();
        auto parts = line.split(',');
        if (header) {
            for (int i = 0; i < parts.size(); ++i) {
                QString col = parts[i].toLower().trimmed().remove('"');
                if (col == "id") idIdx = i;
                else if (col == "name") nameIdx = i;
                else if (col.contains("categor") || col == "genre") catIdx = i;
            }
            header = false;
            continue;
        }
        if (parts.size() <= qMax(idIdx, nameIdx)) continue;
        QString id = parts[idIdx].trimmed().remove('"').toLower();
        QString name = parts[nameIdx].trimmed().remove('"').toLower();
        QString cat = (catIdx >= 0 && parts.size() > catIdx) ? parts[catIdx].trimmed().remove('"') : "";
        if (!id.isEmpty() && !cat.isEmpty()) genreById[id] = cat;
        if (!name.isEmpty() && !cat.isEmpty()) genreByName[name] = cat;
    }
}

void MainWindow::loadCountries()
{
    QStringList candidates = {
        dataDir + "/countries.csv",
        dataDir + "/data/countries.csv",
        QDir::currentPath() + "/data/countries.csv",
        QCoreApplication::applicationDirPath() + "/data/countries.csv"
    };
    QString csv;
    for (const QString &c : candidates) {
        if (QFile::exists(c)) { csv = c; break; }
    }
    if (csv.isEmpty()) return;

    QFile file(csv);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QTextStream in(&file);
    bool header = true;
    int nameIdx = 0, codeIdx = 1, flagIdx = 3;
    while (!in.atEnd()) {
        QString line = in.readLine();
        auto parts = line.split(',');
        if (header) {
            for (int i = 0; i < parts.size(); ++i) {
                QString col = parts[i].toLower().trimmed().remove('"');
                if (col == "name") nameIdx = i;
                else if (col == "code") codeIdx = i;
                else if (col == "flag") flagIdx = i;
            }
            header = false;
            continue;
        }
        if (parts.size() <= qMax(codeIdx, nameIdx)) continue;
        QString code = parts[codeIdx].trimmed().remove('"').toLower();
        QString name = parts[nameIdx].trimmed().remove('"');
        QString flag = (parts.size() > flagIdx) ? parts[flagIdx].trimmed().remove('"') : "";
        if (!code.isEmpty()) {
            CountryInfo info;
            info.name = name.isEmpty() ? code.toUpper() : name;
            info.flag = flag.isEmpty() ? "🏳️" : flag;
            countries[code] = info;
        }
    }
}

QString MainWindow::lookupGenre(const Channel &ch) const
{
    QString id = ch.tvgId.toLower();
    if (genreById.contains(id)) return genreById[id];
    QString name = ch.name.toLower();
    name.remove(QRegularExpression(R"(\s*\([^)]*\)\s*)"));
    name.remove(QRegularExpression(R"(\s*\[.*?\]\s*)"));
    name = name.trimmed();
    if (genreByName.contains(name)) return genreByName[name];
    return ch.group;
}

void MainWindow::renderChannels(const QVector<Channel> &channels, const QString &filter)
{
    channelsTable->setRowCount(0);
    int row = 0;
    for (const auto &ch : channels) {
        if (!filter.isEmpty()) {
            if (!ch.name.toLower().contains(filter) &&
                !ch.genre.toLower().contains(filter) &&
                !ch.url.toLower().contains(filter)) {
                continue;
            }
        }

        channelsTable->insertRow(row);

        auto *nameItem = new QTableWidgetItem(ch.name);
        nameItem->setData(Qt::UserRole, ch.url);
        channelsTable->setItem(row, 0, nameItem);

        channelsTable->setItem(row, 1, new QTableWidgetItem(ch.genre.isEmpty() ? "General" : ch.genre));

        auto *urlItem = new QTableWidgetItem(ch.url);
        urlItem->setToolTip(ch.url);
        channelsTable->setItem(row, 2, urlItem);

        // Actions widget
        auto *actions = new QWidget;
        auto *h = new QHBoxLayout(actions);
        h->setContentsMargins(2, 2, 2, 2);
        h->setSpacing(4);

        auto *playBtn = new QPushButton("Play");
        playBtn->setProperty("url", ch.url);
        playBtn->setProperty("name", ch.name);
        connect(playBtn, &QPushButton::clicked, this, &MainWindow::onPlayClicked);
        h->addWidget(playBtn);

        auto *hdmiBtn = new QPushButton("HDMI");
        hdmiBtn->setProperty("url", ch.url);
        hdmiBtn->setProperty("name", ch.name);
        connect(hdmiBtn, &QPushButton::clicked, this, &MainWindow::onHdmiClicked);
        h->addWidget(hdmiBtn);

        auto *castBtn = new QPushButton("CAST");
        castBtn->setProperty("url", ch.url);
        castBtn->setProperty("name", ch.name);
        if (ch.url == castPlayingUrl) {
            castBtn->setStyleSheet("QPushButton { background: #198754; color: white; }");
        }
        connect(castBtn, &QPushButton::clicked, this, &MainWindow::onCastClicked);
        h->addWidget(castBtn);

        h->addStretch();
        channelsTable->setCellWidget(row, 3, actions);

        if (ch.url == currentPlayingUrl) {
            channelsTable->item(row, 0)->setBackground(QColor("#1d3a28"));
        }

        ++row;
    }
}

void MainWindow::onChannelFilterChanged(const QString &text)
{
    renderChannels(allChannels, text.toLower());
}

void MainWindow::onPlayClicked()
{
    auto *btn = qobject_cast<QPushButton*>(sender());
    if (!btn) return;
    QString url = btn->property("url").toString();
    QString name = btn->property("name").toString();
    playStream(url, name);
}

void MainWindow::playStream(const QString &url, const QString &name)
{
    currentPlayingUrl = url;
    playerTitle->setText(name);
    showSystemCommand(url);
    writePlayFile(url);

    // HTML pages: open in browser instead of media player
    if (url.contains(QRegularExpression(R"(\.html?(\?|$))", QRegularExpression::CaseInsensitiveOption))) {
        QDesktopServices::openUrl(QUrl(url));
        playerStatus->setText("Opened in browser");
        playerStatus->setStyleSheet("background: #0dcaf0; color: black; padding: 2px 8px; border-radius: 4px;");
        updateStatus("HTML stream opened in browser: " + name);
        renderChannels(allChannels, channelFilter->text().toLower());
        return;
    }

    playerStatus->setText("Connecting...");
    playerStatus->setStyleSheet("background: #ffc107; color: black; padding: 2px 8px; border-radius: 4px;");

    mediaPlayer->setSource(QUrl(url));
    mediaPlayer->play();

    renderChannels(allChannels, channelFilter->text().toLower());
}

void MainWindow::onHdmiClicked()
{
    auto *btn = qobject_cast<QPushButton*>(sender());
    if (!btn) return;
    QString url = btn->property("url").toString();
    QString name = btn->property("name").toString();

    if (hdmiPlayingUrl == url) {
        writePlayFile("STOP");
        hdmiPlayingUrl.clear();
        updateStatus("HDMI stopped.");
        return;
    }

    writePlayFile(url);
    QFile hdmiFile(playDir + "/hdmi.txt");
    if (hdmiFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        hdmiFile.write(url.toUtf8());
    }
    hdmiPlayingUrl = url;
    showSystemCommand(url);
    updateStatus("HDMI: " + name + " (wrote to play/play.txt + hdmi.txt)");
}

void MainWindow::onCastClicked()
{
    auto *btn = qobject_cast<QPushButton*>(sender());
    if (!btn) return;
    QString url = btn->property("url").toString();
    QString name = btn->property("name").toString();

    if (castPlayingUrl == url) {
        stopCast();
        return;
    }
    startCast(url, name);
}

void MainWindow::initCast()
{
#ifdef HAVE_WEBENGINE
    if (castView) return;

    castView = new QWebEngineView(this);
    castView->setVisible(false); // hidden helper
    castView->settings()->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    castView->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);

    QString htmlPath = QCoreApplication::applicationDirPath() + "/../resources/cast.html";
    if (!QFile::exists(htmlPath)) {
        htmlPath = QDir::currentPath() + "/resources/cast.html";
    }
    if (!QFile::exists(htmlPath)) {
        // Fallback: load from data URL / embedded
        castStatusLabel->setText("Cast: helper missing");
        updateStatus("cast.html not found next to binary or in resources/");
        return;
    }

    connect(castView, &QWebEngineView::loadFinished, this, &MainWindow::onCastPageLoaded);
    castView->load(QUrl::fromLocalFile(QFileInfo(htmlPath).absoluteFilePath()));
    castStatusLabel->setText("Cast: loading...");
#else
    castStatusLabel->setText("Cast: WebEngine not built");
    updateStatus("Rebuild with Qt WebEngine for native Chromecast support.");
#endif
}

#ifdef HAVE_WEBENGINE
void MainWindow::onCastPageLoaded(bool ok)
{
    if (ok) {
        castPageReady = true;
        castStatusLabel->setText("Cast: ready");
        updateStatus("Chromecast helper ready. Click CAST on a channel.");
    } else {
        castStatusLabel->setText("Cast: load failed");
        updateStatus("Failed to load Cast helper page.");
    }
}
#endif

void MainWindow::startCast(const QString &url, const QString &name)
{
#ifdef HAVE_WEBENGINE
    if (!castView || !castPageReady) {
        initCast();
        updateStatus("Cast helper not ready yet. Try again in a second.");
        return;
    }

    // Escape for JS
    QString jsUrl = url;
    jsUrl.replace("\\", "\\\\").replace("'", "\\'");
    QString jsName = name;
    jsName.replace("\\", "\\\\").replace("'", "\\'");

    QString script = QString("startCast('%1', '%2').then(function(){ console.log('ok'); }).catch(function(e){ console.error(e); });")
                         .arg(jsUrl, jsName);

    castView->page()->runJavaScript(script, [this, url, name](const QVariant &result) {
        Q_UNUSED(result);
        castPlayingUrl = url;
        castStatusLabel->setText("Cast: " + name);
        updateStatus("Casting " + name);
        renderChannels(allChannels, channelFilter->text().toLower());
    });
#else
    // Fallback
    QDesktopServices::openUrl(QUrl(url));
    updateStatus("CAST: Opened in browser (install Qt WebEngine for native Cast).");
#endif
}

void MainWindow::stopCast()
{
#ifdef HAVE_WEBENGINE
    if (castView && castPageReady) {
        castView->page()->runJavaScript("stopCast();");
    }
#endif
    castPlayingUrl.clear();
    castStatusLabel->setText("Cast: idle");
    updateStatus("Cast stopped.");
    renderChannels(allChannels, channelFilter->text().toLower());
}

void MainWindow::onStopClicked()
{
    stopPlayer();
    stopCast();
    writePlayFile("STOP");
    hdmiPlayingUrl.clear();
    updateStatus("Playback stopped.");
}

void MainWindow::stopPlayer()
{
    if (videoWidget && videoWidget->isFullScreen()) {
        videoWidget->setFullScreen(false);
    }
    mediaPlayer->stop();
    mediaPlayer->setSource(QUrl());
    currentPlayingUrl.clear();
    playerTitle->setText("Local Embedded Player");
    playerStatus->setText("Idle");
    playerStatus->setStyleSheet("background: #6c757d; color: white; padding: 2px 8px; border-radius: 4px;");
    playerCmd->clear();
    renderChannels(allChannels, channelFilter->text().toLower());
}

void MainWindow::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
        playerStatus->setText("Playing");
        playerStatus->setStyleSheet("background: #198754; color: white; padding: 2px 8px; border-radius: 4px;");
    } else if (status == QMediaPlayer::InvalidMedia) {
        playerStatus->setText("Error");
        playerStatus->setStyleSheet("background: #dc3545; color: white; padding: 2px 8px; border-radius: 4px;");
    }
}

void MainWindow::onPlayerError(QMediaPlayer::Error error, const QString &errorString)
{
    Q_UNUSED(error);
    playerStatus->setText("Error");
    playerStatus->setStyleSheet("background: #dc3545; color: white; padding: 2px 8px; border-radius: 4px;");
    updateStatus("Player error: " + errorString);
}

void MainWindow::showSystemCommand(const QString &url)
{
    playerCmd->setPlainText(systemCommand(url));
}

QString MainWindow::systemCommand(const QString &url) const
{
    bool sndOn = sndCheck->isChecked();
    QString adev = sndOn ? "alsa/plughw:Headphones,0" : "alsa/plughw:vc4hdmi0,0";
    QStringList args;
    args << "mpv" << "--ao=alsa" << "--audio-device=" + adev
         << "--hwdec=v4l2m2m-copy" << "--vo=gpu" << "--gpu-context=drm"
         << "--fs" << "--cache=yes";
    if (url.contains("youtube.com") || url.contains("youtu.be")) {
        args << "--ytdl-format='bv*[height<=720][fps<=30][vcodec^=avc1]+ba/18'";
    } else {
        args << "--hls-bitrate=3100000";
    }
    args << "--" << "'" + url + "'";
    return args.join(" ");
}

void MainWindow::writePlayFile(const QString &content)
{
    QFile f(playDir + "/play.txt");
    if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        f.write(content.toUtf8());
        if (!content.endsWith('\n')) f.write("\n");
    }
}

void MainWindow::updateStatus(const QString &msg)
{
    statusLine->setText(msg);
    alertLabel->setText(msg);
    alertLabel->setVisible(true);
    QTimer::singleShot(4000, alertLabel, &QLabel::hide);
}

