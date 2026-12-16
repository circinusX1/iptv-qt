#include <QMainWindow>
#include <QMediaPlayer>
#include <QVideoWidget>
#include <QAudioOutput>
#include <QTableWidget>
#include <QListWidget>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>
#include <QCheckBox>
#include <QSplitter>
#include <QMap>
#include <QVector>

#ifdef HAVE_WEBENGINE
#include <QWebEngineView>
#include <QWebEnginePage>
#endif

struct Channel {
    QString name;
    QString genre;
    QString group;
    QString url;
    QString tvgId;
};

struct PlaylistInfo {
    QString file;
    QString display;
    QString countryName;
};

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onPlaylistDoubleClicked(QListWidgetItem *item);
    void onCountryFilterChanged(const QString &text);
    void onChannelFilterChanged(const QString &text);
    void onGlobalSearchTextChanged(const QString &text);
    void onGlobalChannelSearch();
    void onPlayClicked();
    void onHdmiClicked();
    void onCastClicked();
    void onStopClicked();
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onPlayerError(QMediaPlayer::Error error, const QString &errorString);
    void onResetCountries();
#ifdef HAVE_WEBENGINE
    void onCastPageLoaded(bool ok);
#endif

private:
    void setupUi();
    void loadPlaylists();
    void populatePlaylistList(const QVector<PlaylistInfo> &list);
    void loadChannels(const QString &fileName);
    QVector<Channel> parseM3u(const QString &path);
    QVector<Channel> parseCoolTvCsv(const QString &path);
    void renderChannels(const QVector<Channel> &channels, const QString &filter);
    void playStream(const QString &url, const QString &name);
    void stopPlayer();
    void updateStatus(const QString &msg);
    void showSystemCommand(const QString &url);
    QString systemCommand(const QString &url) const;
    void writePlayFile(const QString &content);
    void loadGenres();
    void loadCountries();
    QString lookupGenre(const Channel &ch) const;
    void initCast();
    void startCast(const QString &url, const QString &name);
    void stopCast();
    void searchAllChannels(const QString &query);
    bool channelMatches(const Channel &ch, const QString &query, const QRegularExpression *wildcardRe) const;

    // UI
    QListWidget *playlistList;
    QLineEdit *countryFilter;
    QLineEdit *globalChannelSearch;
    QPushButton *globalSearchBtn;
    QTableWidget *channelsTable;
    QLineEdit *channelFilter;
    QVideoWidget *videoWidget;
    QLabel *playerTitle;
    QLabel *playerStatus;
    QTextEdit *playerCmd;
    QPushButton *stopBtn;
    QCheckBox *sndCheck;
    QLabel *statusLine;
    QLabel *alertLabel;
    QLabel *castStatusLabel;
    QPushButton *findCastBtn;

    // Player
    QMediaPlayer *mediaPlayer;
    QAudioOutput *audioOutput;

#ifdef HAVE_WEBENGINE
    QWebEngineView *castView;
    bool castPageReady = false;
#endif

    // Data
    QVector<PlaylistInfo> allPlaylists;
    QVector<Channel> allChannels;
    QString currentPlayingUrl;
    QString hdmiPlayingUrl;
    QString castPlayingUrl;
    QString streamsDir;
    QString dataDir;
    QString playDir;

    // Genre index
    QMap<QString, QString> genreById;
    QMap<QString, QString> genreByName;

    // Country index: code -> {flag, name}
    struct CountryInfo { QString flag; QString name; };
    QMap<QString, CountryInfo> countries;
};