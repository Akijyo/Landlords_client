#include "MediaPlaylist.h"

/*
 * 构造函数
 * 初始化成员变量
 */
MediaPlaylist::MediaPlaylist(QObject* parent)
    : QObject(parent),
    m_currentIndex(-1),                    // -1 表示“当前未播放任何媒体”
    m_playbackMode(PlaybackMode::Sequential),
    m_player(nullptr)
{
}

/*
 * 绑定 QMediaPlayer
 *
 * 说明：
 * - MediaPlaylist 本身不负责音频输出
 * - 它只是“监听播放器状态 + 切换 source”
 */
void MediaPlaylist::setPlayer(QMediaPlayer* player)
{
    // 如果之前已经绑定过播放器，先断开信号
    if (m_player)
    {
        disconnect(m_player, nullptr, this, nullptr);
    }

    m_player = player;

    // 监听媒体状态变化
    if (m_player)
    {
        connect(m_player,
            &QMediaPlayer::mediaStatusChanged,
            this,
            &MediaPlaylist::handleMediaStatusChanged);
    }
}

/*
 * 添加单个媒体
 */
void MediaPlaylist::addMedia(const QUrl& url)
{
    m_medias.append(url);
}

/*
 * 批量添加媒体
 */
void MediaPlaylist::addMedias(const QVector<QUrl>& urls)
{
    m_medias += urls;
}

/*
 * 清空播放列表
 */
void MediaPlaylist::clear()
{
    m_medias.clear();
    m_currentIndex = -1;
}

/*
 * 返回播放列表大小
 */
int MediaPlaylist::mediaCount() const
{
    return m_medias.size();
}

/*
 * 返回当前播放索引
 */
int MediaPlaylist::currentIndex() const
{
    return m_currentIndex;
}

/*
 * 返回当前播放媒体
 */
QUrl MediaPlaylist::currentMedia() const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_medias.size())
        return {};
    return m_medias[m_currentIndex];
}

/*
 * 设置当前播放索引
 * 行为等价于 Qt 5: QMediaPlaylist::setCurrentIndex
 */
void MediaPlaylist::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_medias.size())
        return;

    playIndex(index);
}

/*
 * 播放下一首
 * 根据当前播放模式决定行为
 */
void MediaPlaylist::next()
{
    if (m_medias.isEmpty())
        return;

    switch (m_playbackMode)
    {
    case PlaybackMode::Sequential:
        if (m_currentIndex + 1 < m_medias.size())
            playIndex(m_currentIndex + 1);
        break;

    case PlaybackMode::Loop:
        playIndex((m_currentIndex + 1) % m_medias.size());
        break;

    case PlaybackMode::CurrentItemInLoop:
        playIndex(m_currentIndex);
        break;

    case PlaybackMode::CurrentItemOnce:
        // ★ 单次播放：什么都不做，播放自然停止
        break;

    case PlaybackMode::Random:
        playIndex(randomIndex());
        break;
    }
}


/*
 * 播放上一首
 */
void MediaPlaylist::previous()
{
    if (m_medias.isEmpty())
        return;

    if (m_currentIndex > 0)
    {
        playIndex(m_currentIndex - 1);
    }
    else if (m_playbackMode == PlaybackMode::Loop)
    {
        playIndex(m_medias.size() - 1);
    }
}

/*
 * 设置播放模式
 */
void MediaPlaylist::setPlaybackMode(PlaybackMode mode)
{
    m_playbackMode = mode;
}

/*
 * 获取播放模式
 */
PlaybackMode MediaPlaylist::playbackMode() const
{
    return m_playbackMode;
}

/*
 * 真正执行播放指定索引
 * 这是播放逻辑的核心
 */
void MediaPlaylist::playIndex(int index)
{
    if (!m_player)
        return;

    m_currentIndex = index;

    // 设置媒体源
    m_player->setSource(m_medias[index]);

    // 开始播放
    m_player->play();

    // 通知外部（UI）
    emit currentIndexChanged(index);
    emit mediaChanged(m_medias[index]);
}

/*
 * 监听媒体状态变化
 * 当一首歌播放完毕时，自动切歌
 */
void MediaPlaylist::handleMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    if (status == QMediaPlayer::EndOfMedia)
    {
        next();
    }
}

/*
 * 生成随机索引
 * 避免随机到当前正在播放的那一首
 */
int MediaPlaylist::randomIndex() const
{
    if (m_medias.size() <= 1)
        return m_currentIndex;

    int index;
    do
    {
        index = QRandomGenerator::global()->bounded(m_medias.size());
    } while (index == m_currentIndex);

    return index;
}
