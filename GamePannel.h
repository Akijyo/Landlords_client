#pragma once

#include <QMainWindow>                                // 主窗口基类
#include <QMap>                                       // Qt 映射容器
#include <QVector>                                    // Qt 动态数组
#include <QSet>                                       // Qt 集合
#include <QPixmap>                                    // 图片
#include <QPoint>                                     // 坐标点
#include <QSize>                                      // 尺寸
#include <QJsonArray>                                 // JSON 数组（客户端解析）
#include <QJsonObject>                                // JSON 对象（客户端解析）

#include "ui_GamePannel.h"                           // Qt Designer 生成的 UI 头文件

#include "Card.h"                                    // 卡牌数据结构
#include "Cards.h"                                   // 卡牌集合
#include "CardPanel.h"                               // 单张牌的控件
#include "Player.h"                                  // 玩家数据结构
#include "ButtonGroup.h"                             // 底部按钮组
#include "Animation.h"                               // 牌型动画特效
#include "EndingPanel.h"                             // 结算面板
#include "Ticking.h"                                 // 倒计时控件
#include "BGMcontrol.h"                              // 音乐音效控制

#include "net/DdzClient.h"                           // ✅ 联机：WebSocket 客户端

/*
 * GamePannel（联机版）
 * ------------------
 * 该类以你提供的“单机版 GamePannel”为 UI/动画/交互基准，
 * 将 GameControl 的“本地逻辑驱动”替换为“服务端消息驱动”：
 *
 *  - 登录：由 LoginDialog 完成，获得 token/user_id
 *  - 匹配：join / cancel_match
 *  - 房间：ready -> deal -> call -> turn/play/pass -> game_over
 *
 * 重要约定：
 *  - 服务端使用 seat(0/1/2) 表示房间座位；
 *  - 客户端固定 UI 三个位置：左(0) / 我(1) / 右(2)
 *  - 映射关系：
 *      我在房间的 seat = selfSeat
 *      左玩家 seat = (selfSeat + 2) % 3
 *      右玩家 seat = (selfSeat + 1) % 3
 */
class GamePannel : public QMainWindow
{
    Q_OBJECT

public:
    // 游戏阶段（用于 UI 状态机）
    enum class GameState
    {
        Lobby,                                       // 大厅：刚登录/未开始匹配
        Matching,                                    // 正在匹配队列
        WaitingReady,                                // 已匹配进房间，等待三人准备
        Dealing,                                     // 发牌动画阶段
        Bidding,                                     // 叫分/抢地主阶段
        Playing,                                     // 出牌阶段
        Finished                                     // 一局结束（显示结算面板）
    };

    // 玩家 UI 上下文（基本完全沿用单机版）
    class PlayerContext
    {
    public:
        enum CardAlign { Horizontal, Vertical };     // 手牌排列方向（横向/纵向）

        QRect      cardAreaRect;                     // 手牌区域
        QRect      playAreaRect;                     // 出牌区域
        CardAlign  cardAlign = Horizontal;           // 默认横向
        bool       isFrontSide = true;               // 是否显示正面
        QLabel*    infoLabel = nullptr;              // “不出/叫地主”等提示
        QLabel*    roleImage = nullptr;              // 角色头像
        Cards      lastPlayCards;                    // 上一次打出的牌（用于清台）
    };

    // 单机版已有的动画枚举（保留：叫分/炸弹/飞机等）
    enum WindowAnimation
    {
        BetScore,
        Joker,
        Bomb,
        Plane,
        SeqSingle,
        SeqPair
    };

public:
    // ✅ 构造：从 main.cpp 传入登录后的信息
    GamePannel(const QString& host,
               int port,
               const QString& username,
               const QString& token,
               qint64 userId,
               QWidget* parent = nullptr);

    ~GamePannel() override;

protected:
    void paintEvent(QPaintEvent* event) override;    // 绘制背景
    bool eventFilter(QObject* obj, QEvent* event) override; // 选牌/拖选

private:
    // ============================= 初始化 =============================
    void initPlayers();                              // 初始化 3 个 Player（不再使用 GameControl）
    void initNetwork();                              // 初始化 WebSocket 客户端与信号槽
    void applyPendingTurnAfterAnim();                // 动画结束后处理缓存的 turn/call_turn


    void initCardsData();                            // 切割卡牌图片，建立 Card -> CardPanel 映射
    void cropCardImages(QPixmap& pixmap, int x, int y, Card& c);

    void initButtonGroup();                          // 初始化底部按钮（匹配/准备/叫分/出牌）
    void initPlayerContext();                        // 初始化 3 个玩家的 UI 区域
    void initCardsScene();                           // 初始化底牌/移动牌/地主牌 UI
    void initUserTicking();                          // 初始化用户倒计时

    // ============================= 工具函数 =============================
    int  leftSeat() const;                           // 计算左玩家 seat
    int  rightSeat() const;                          // 计算右玩家 seat
    int  uiIndexFromSeat(int seat) const;            // seat -> UI index(0/1/2)
    Player* playerFromSeat(int seat) const;          // seat -> Player*
    int  seatFromPlayer(Player* p) const;            // Player* -> seat（若未知返回 -1）

    Card cardFromServerId(int id) const;             // 服务端 card_id -> 本地 Card
    int  serverIdFromCard(const Card& c) const;      // 本地 Card -> 服务端 card_id

    void setState(GameState st);                     // 切换状态并刷新按钮页
    void resetRoundUi();                             // 新一局开始前：清 UI

    // ============================= 发牌动画 =============================
    void startDealCardAnimation();                   // 51 张发牌（中心 -> 三家）
    void startBaseToLordAnimation();                 // 3 张底牌飞到顶部
    void startLordToHandAnimation();                 // 3 张底牌飞到地主手里·

    void prepareBottomCardPanels();                  // 根据 bottomCards 设置 3 张地主牌面板（背面显示）

    // ============================= 业务 UI 更新 =============================
    void updatePlayerScores();                       // 刷新右上角分数

    void disposHandCards(Player* player, const Cards& hcards); // 给玩家发“已知牌”（仅自己/地主补牌）
    void updateHandCardsPanel(Player* player);       // 刷新某个玩家的手牌布局

    void setOpponentHandCount(int seat, int count);  // 设置对手手牌数（背面牌堆）

    void onPlayerGrabLordBet(Player* player, int bet, bool first); // 叫分提示
    void onResponsePlayCards(Player* player, const Cards& playCards); // 出牌提示

    void showPlayerRoleImage();                      // 显示地主/农民头像
    void showAnimation(WindowAnimation type, int bet = 0); // 牌型/叫分动画

    void showEndingPanel();   // ✅ 联机：展示结算面板

    // ============================= 用户操作 =============================
    void onUserPlayCards();                          // “出牌”按钮
    void onUserPassCards();                          // “不出”按钮
    void onUserTimeOut();                            // 倒计时到 0（自动出/不出）

private:
    // ============================= Qt UI =============================
    Ui::GamePannelClass ui;                          // UI 对象

    // ============================= 联机信息 =============================
    QString   m_host;                                // 服务器 host
    int       m_port = 0;                            // 服务器端口
    QString   m_username;                            // 本地显示用户名
    QString   m_token;                               // 登录 token
    qint64    m_userId = 0;                           // 自己的 user_id

    DdzClient* m_client = nullptr;                   // WebSocket 客户端

    qint64    m_roomId = 0;                           // 房间号
    int       m_selfSeat = -1;                        // 自己在房间的 seat
    QVector<qint64> m_roomPlayers;                   // room_ready/reconnect_state 中的 players
    QMap<int, qint64> m_seatToUserId;               // seat -> user_id（用于显示昵称/性别）


    int       m_bestBid = 0;                          // 当前最高叫分
    int       m_bidActionCount = 0;                   // 已发生的叫分次数（用于区分“叫/抢”语音）
    int       m_landlordSeat = -1;                    // 地主 seat
    int       m_lastWinnerSeat = -1;                 // 赢家 seat（用于结算面板）


    // 发牌数据（deal 消息提供）
    QVector<Card> m_myDealCards;                     // 自己 17 张牌（动画中逐步加入手牌）
    QVector<Card> m_bottomCards;                     // 3 张底牌

    int       m_dealStep = 0;                         // 0~50：当前发牌动画步数
    int       m_myDealIndex = 0;                      // 自己已经发到第几张
    bool      m_inDealAnim = false;                   // 是否正在发牌动画
    bool      m_inLordAnim = false;                   // 是否正在“底牌飞手里”动画

    // turn 消息可能在动画期间到达：先缓存，动画结束再应用
    bool      m_pendingTurnAfterAnim = false;        // 是否缓存了 turn/call_turn
    int       m_pendingTurnSeat = -1;                 // 缓存的 seat
    bool      m_pendingTurnIsPlay = false;           // true=turn(出牌) false=call_turn(叫分)

    // 服务器台面待压牌（用于 UI 决策/显示）
    int       m_pendingSeat = -1;                     // 上一手出牌的 seat（-1 表示台面为空）
    Cards     m_pendingCards;                         // 上一手出的牌

    int       m_currentTurnSeat = -1;                 // 当前轮到谁
    bool      m_turnCanPass = false;                  // 当前回合是否允许“不出”（由 turn.can_pass 给出）


    // ============================= 玩家与 UI 映射 =============================
    QVector<Player*> m_playerList;                   // 固定顺序：左(0) / 我(1) / 右(2)
    QMap<int, Player*> m_seatToPlayer;               // seat -> Player*

    Player*   m_me = nullptr;                         // 便捷指针：我（m_playerList[1]）

    // 对手背面手牌堆（联机不知对手牌，只显示背面数量）
    QVector<CardPanel*> m_leftBackPanels;            // 左对手背面牌堆
    QVector<CardPanel*> m_rightBackPanels;           // 右对手背面牌堆

    // ============================= 卡牌资源与控件 =============================
    QPixmap   m_background;                           // 背景图
    QMap<Card, CardPanel*> m_cardMap;                // 每一张牌的唯一面板（正反面）

    QSize     cardSize;                               // 单张牌尺寸
    QPixmap   m_cardFrontImage;                       // 单张牌正面临时切片（切图时复用）

    QPixmap   m_cardBackImage;                        // 牌背图片

    QMap<Player*, PlayerContext> m_playerContextMap; // Player -> UI 上下文

    QPoint    m_baseCardPos;                          // 牌堆中心点
    CardPanel* m_baseCardPanel = nullptr;            // 中心底牌（牌堆）
    CardPanel* m_moveCardPanel = nullptr;            // 发牌动画的“移动牌”

    QVector<CardPanel*> m_lordCardPanelList;         // 顶部三张“地主底牌”面板
    QVector<CardPanel*> m_lordMovingPanels;          // 动画用的 3 张移动面板

    // ============================= 交互/动画/音效 =============================
    GameState m_state = GameState::Lobby;             // 当前游戏状态

    Animation*  m_animation = nullptr;               // 特效动画

    CardPanel*  m_curSelCard = nullptr;              // 拖选：当前命中的牌
    QSet<CardPanel*> m_selectedCardSet;              // 选中的牌集合
    bool        m_dragActive = false;                 // 是否处于拖选
    bool        m_dragTargetSelected = false;         // 拖选时目标牌应变为选中/取消

    EndingPanel* m_endingPanel = nullptr;            // 结算面板
    Ticking*     m_userTicking = nullptr;            // 倒计时
    BGMcontrol*  m_bgm = nullptr;                    // 音效/音乐
};

