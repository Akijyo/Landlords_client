#pragma once
/*
 * MediaPlaylist
 * --------------
 * Qt 6 下“等价于 QMediaPlaylist”的播放列表管理类
 *
 * 设计目标：
 *  - 不依赖 Qt 6 已移除的 QMediaPlaylist
 *  - 自己维护媒体列表
 *  - 自动与 QMediaPlayer 协作
 *  - 行为尽量贴近 Qt 5 的 QMediaPlaylist
 */

#include <QObject>          // Qt 对象基类（信号/槽必须）
#include <QMediaPlayer>     // Qt 6 的媒体播放器
#include <QVector>          // Qt 容器，用来存放媒体列表
#include <QUrl>             // 媒体资源的统一表示（本地/网络）
#include <QRandomGenerator> // Qt 随机数工具（随机播放）

 /*
  * 播放模式枚举
  * 对应 Qt 5: QMediaPlaylist::PlaybackMode
  */
enum class PlaybackMode
{
    Sequential,         // 顺序播放（播到最后停止）
    Loop,               // 列表循环（播完从头开始）
    CurrentItemInLoop,  // 单曲循环
	CurrentItemOnce,    // 播放一次（播完停止）
    Random              // 随机播放
};

class MediaPlaylist : public QObject
{
    Q_OBJECT    // 启用 Qt 的元对象系统（信号/槽）

public:
    explicit MediaPlaylist(QObject* parent = nullptr);

    /* ========= 播放列表内容管理 ========= */

    // 添加一首媒体（本地文件 / 网络 / 流）
    void addMedia(const QUrl& url);

    // 批量添加媒体
    void addMedias(const QVector<QUrl>& urls);

    // 清空播放列表
    void clear();

    // 播放列表中媒体数量
    int mediaCount() const;

    // 当前正在播放的索引
    int currentIndex() const;

    // 当前正在播放的媒体 URL
    QUrl currentMedia() const;

    /* ========= 播放控制 ========= */

    // 设置当前播放索引（并立即播放）
    void setCurrentIndex(int index);

    // 播放下一首（根据播放模式）
    void next();

    // 播放上一首
    void previous();

    /* ========= 播放模式 ========= */

    // 设置播放模式（顺序 / 循环 / 随机）
    void setPlaybackMode(PlaybackMode mode);

    // 获取当前播放模式
    PlaybackMode playbackMode() const;

    /* ========= 播放器绑定 ========= */

    /*
     * 将播放列表绑定到一个 QMediaPlayer
     * MediaPlaylist 本身不播放音乐，
     * 它只是“告诉 QMediaPlayer 播什么”
     */
    void setPlayer(QMediaPlayer* player);

signals:
    /*
     * 当前播放索引发生变化
     * 对应 Qt 5: currentIndexChanged(int)
     */
    void currentIndexChanged(int index);

    /*
     * 当前媒体发生变化
     * 可用于 UI 显示歌曲名
     */
    void mediaChanged(const QUrl& url);

private slots:
    /*
     * 监听播放器状态变化
     * 用于“播完自动切下一首”
     */
    void handleMediaStatusChanged(QMediaPlayer::MediaStatus status);

private:
    /* ========= 内部辅助函数 ========= */

    // 真正执行播放指定索引
    void playIndex(int index);

    // 获取一个随机索引（避免和当前重复）
    int randomIndex() const;

private:
    /* ========= 成员变量 ========= */

    QVector<QUrl>   m_medias;        // 媒体列表
    int             m_currentIndex;  // 当前索引
    PlaybackMode    m_playbackMode;  // 当前播放模式
    QMediaPlayer* m_player;        // 绑定的播放器（不负责创建/销毁）
};
