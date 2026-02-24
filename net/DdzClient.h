#pragma once

#include <QObject>                 // Qt 元对象系统（信号/槽）
#include <QJsonObject>             // JSON 对象
#include <QJsonArray>              // JSON 数组
#include <QWebSocket>              // Qt WebSocket 客户端
#include <QUrl>                    // URL

/*
 * DdzClient
 * ---------
 * 与服务端（Boost.Beast + WS）进行通讯的网络客户端。
 *
 * 服务器协议（来自 server/src/http/ws_session.cpp）：
 *  - 客户端：发送 JSON {"type": "join"/"cancel_match"/"ready"/"call"/"play"/"pass"/"leave"}
 *  - 服务端：推送各种 *ok/*fail 以及 deal/turn/game_over 等事件。
 *
 * 说明：
 *  - 该类只负责“网络 + 协议解析”，不负责 UI 逻辑。
 *  - UI（GamePannel）只需要 connect 对应信号即可。
 */
class DdzClient final : public QObject
{
    Q_OBJECT

public:
    explicit DdzClient(QObject* parent = nullptr);                         // 构造

    // ======================== 连接/断开 ========================
    void connectToServer(const QUrl& wsUrl);                               // 连接到 WS（ws://host:port/ws?token=...）
    void disconnectFromServer();                                           // 主动断开

    bool isConnected() const;                                              // 是否已连接

    // ======================== 发送指令 ========================
    void sendJoin();                                                       // 加入匹配队列
    void sendCancelMatch();                                                // 取消匹配
    void sendReady();                                                      // 房间准备
    void sendCall(int score);                                              // 叫/抢地主（0/1/2/3）
    void sendPlay(const QList<int>& cardIds);                              // 出牌（cardIds 为 0~53）
    void sendPass();                                                       // 不出
    void sendLeave();                                                      // 离开房间（回到大厅）

signals:
    // ======================== 连接状态 ========================
    void sigConnected();                                                   // WS 已连接
    void sigDisconnected();                                                // WS 已断开
    void sigError(const QString& msg);                                     // 网络/协议错误

    // ======================== 鉴权/大厅阶段（连接 & 排队 & 进房间） ========================

    /**
     * @brief WS 鉴权成功（服务器确认 token 有效）
     * @param userId 服务器确认的当前用户 id
     *
     * 触发时机：
     *  - QWebSocket 连接成功后，服务端解析 token 成功会下发 {"type":"authed","user_id":...}
     *
     * UI常见动作：
     *  - 登录窗口关闭 / 进入大厅界面 / 启用“开始匹配”按钮
     */
    void sigAuthed(qint64 userId);

    /**
     * @brief 加入匹配队列成功（开始排队）
     * @param queueSize 当前匹配队列人数（仅用于展示，不影响逻辑）
     *
     * 对应服务端消息：
     *  - {"type":"join_ok","queue_size":N}
     *
     * UI常见动作：
     *  - 切换到“匹配中”状态（显示取消匹配按钮、loading 动画等）
     */
    void sigJoinOk(int queueSize);

    /**
     * @brief 加入匹配队列失败
     * @param msg 失败原因（来自服务端 error.msg 或客户端映射）
     *
     * 常见原因：
     *  - 未鉴权 / token 失效 / 当前状态不允许 join
     *
     * UI常见动作：
     *  - 弹 Toast/MessageBox，并回到“可点击开始匹配”状态
     */
    void sigJoinFail(const QString& msg);

    /**
     * @brief 取消匹配成功（从队列移除）
     *
     * 对应服务端消息：
     *  - {"type":"cancel_ok","removed":true/false}
     *
     * UI常见动作：
     *  - 回到大厅 idle 状态（显示“开始匹配”按钮）
     */
    void sigCancelOk();

    /**
     * @brief 取消匹配失败
     * @param msg 失败原因
     */
    void sigCancelFail(const QString& msg);

    /**
     * @brief 匹配成功，分配房间与座位
     * @param roomId 房间 id（服务端生成，后续所有房间内消息通常带 room_id）
     * @param seat  本玩家在房间内的座位号：0/1/2（三人固定）
     * @param userId 本玩家 user_id（通常等于 sigAuthed 的 userId，部分服务端会重复带）
     *
     * 对应服务端消息：
     *  - {"type":"match_found","room_id":X,"seat":S,"user_id":U,...}
     *
     * UI常见动作：
     *  - 切换到房间界面
     *  - 记录 mySeat，用于 seat→UI位置映射（我永远在中间）
     *  - 显示“准备”按钮
     */
    void sigMatchFound(int roomId, int seat, qint64 userId);

    /**
     * @brief 房间三人信息已就绪（可用于显示对手列表/头像/名字等）
     * @param roomId 房间 id
     * @param players 房间内三人的 user_id 列表（长度=3，索引=seat）
     *
     * 对应服务端消息：
     *  - {"type":"room_ready","room_id":X,"players":[u0,u1,u2]}
     *
     * UI常见动作：
     *  - 在左/右玩家区域显示对手信息（至少显示 userId）
     */
    void sigRoomReady(int roomId, const QList<qint64>& players);

    /**
     * @brief 某个玩家点击“准备”成功（广播）
     * @param roomId 房间 id
     * @param seat 哪个 seat 已准备（0/1/2）
     *
     * 对应服务端消息：
     *  - {"type":"ready_ok","room_id":X,"seat":S,...}
     *
     * UI常见动作：
     *  - seat 对应玩家显示“已准备”标识
     *  - 自己准备后隐藏“准备”按钮（等待发牌）
     */
    void sigReadyOk(int roomId, int seat);

    /**
     * @brief 点击准备失败
     * @param msg 失败原因
     */
    void sigReadyFail(const QString& msg);

    /**
     * @brief 断线重连状态快照（可选实现：恢复局面）
     * @param state 服务端下发的 JSON 原始对象（字段由服务端决定）
     *
     * 对应服务端消息：
     *  - {"type":"reconnect_state", ...}
     *
     * UI常见动作（如果你做重连恢复）：
     *  - 恢复阶段：发牌/叫分/出牌
     *  - 恢复桌面最后一手牌、当前轮到谁、自己手牌等
     *
     * 注意：
     *  - 这里透传 QJsonObject 是为了避免客户端写死字段；你用到哪些字段再逐步解析。
     */
    void sigReconnectState(const QJsonObject& state);


    // ======================== 发牌/叫分/出牌阶段（房间内进行中） ========================

    /**
     * @brief 发牌消息（通常每个玩家各自收到自己的手牌，底牌可能同样下发）
     * @param roomId 房间 id
     * @param seat  服务器标识“这份手牌属于哪个 seat”（通常等于自己的 seat）
     * @param hand  本玩家手牌列表（元素是 0~53 的牌 id，代表具体哪一张牌）
     * @param bottom 底牌 3 张（0~53）——有的服务端会在发牌时就下发，有的会等地主确定后再下发
     * @param handCounts 三家当前手牌数量（长度=3，索引=seat）。如果服务端未提供可能为空。
     *
     * 对应服务端消息（示例）：
     *  - {"type":"deal","room_id":X,"seat":S,"hand":[...],"bottom":[...], ...}
     *
     * UI常见动作：
     *  - 进入“发牌动画”：中心牌堆逐张飞向三家
     *  - 自己逐张翻开加入手牌；对手只增加背面牌数量
     *  - 每张落手播放一次发牌音效
     */
    void sigDeal(int roomId, int seat,
        const QList<int>& hand,
        const QList<int>& bottom,
        const QList<int>& handCounts);

    /**
     * @brief 轮到某个 seat 叫分/抢地主
     * @param roomId 房间 id
     * @param seat 当前轮到谁操作（0/1/2）
     *
     * 对应服务端消息：
     *  - {"type":"call_turn","room_id":X,"seat":S,...}
     *
     * UI常见动作：
     *  - 若 seat==mySeat：显示“不抢/1/2/3”按钮
     *  - 否则：显示“对方思考中/等待对方叫分”提示 + 倒计时
     */
    void sigCallTurn(int roomId, int seat);

    /**
     * @brief 某个 seat 的叫分/抢地主结果（广播）
     * @param roomId 房间 id
     * @param seat 谁做了叫分
     * @param score 该 seat 选择的分数：0/1/2/3（0 表示不叫/不抢）
     * @param bestScore 当前全场最高叫分（用于显示提示；如果服务端未提供可为 -1）
     * @param nextSeat 下一步轮到谁叫分（如果 biddingDone=true，则 nextSeat 可能无意义）
     * @param biddingDone 叫分阶段是否结束
     * @param landlordSeat 地主 seat（仅当 biddingDone=true 时有效，否则可能为 -1）
     * @param handCounts 三家手牌数量（长度=3）。地主确定后地主会变为 20（17+3）。
     *                   若服务端不提供可能为空。
     *
     * 对应服务端消息（示例）：
     *  - {"type":"call_ok","room_id":X,"seat":S,"score":n,"next_seat":k,"bidding_done":bool,...}
     *
     * UI常见动作：
     *  - 显示“X分/不叫/不抢”的提示图 + 语音
     *  - 若 biddingDone=true：
     *      - 显示地主标识
     *      - 播放底牌翻开/飞入地主手牌动画
     *      - 准备进入出牌阶段（地主先手）
     */
    void sigCallOk(int roomId,
        int seat,
        int score,
        int bestScore,
        int nextSeat,
        bool biddingDone,
        int landlordSeat,
        const QList<int>& handCounts);

    /**
     * @brief 轮到某个 seat 出牌（回合开始）
     * @param roomId 房间 id
     * @param seat 当前回合行动者 seat
     *
     * 对应服务端消息：
     *  - {"type":"turn","room_id":X,"seat":S}
     *
     * UI常见动作：
     *  - 若 seat==mySeat：显示“出牌/不出”按钮并允许选牌
     *  - 否则：隐藏按钮，显示对方倒计时/思考
     */
    void sigTurn(int roomId, int seat);

    /**
     * @brief 某个 seat 出牌成功（广播）
     * @param roomId 房间 id
     * @param seat 出牌者 seat
     * @param cards 本次打出的牌（0~53）
     * @param nextSeat 下一回合行动者 seat
     * @param playKind 牌型字符串（用于特效，如 bomb/plane/seq...）。服务端不提供时可能为空。
     * @param multiplier 当前倍数（炸弹/火箭等会提升倍数；服务端不提供时可能为 1）
     * @param trickReset 是否“新一轮”开始（通常表示桌面比较链重置，下家可以任意出）
     * @param lastPlaySeat 当前桌面“最后一次真正出牌”的 seat（用于判断谁是上家）。
     *                    如果服务端不提供可能为 -1；若 trickReset=true，lastPlaySeat 也可能无意义。
     * @param handCounts 三家剩余手牌数量（长度=3）。若服务端不提供可能为空。
     *
     * 对应服务端消息（示例）：
     *  - {"type":"play_ok","room_id":X,"seat":S,"cards":[...],"next_seat":k,...}
     *
     * UI常见动作：
     *  - 桌面显示 cards
     *  - 出牌者手牌区减少对应牌
     *  - 播放牌型特效/语音
     *  - 若 trickReset=true：清理桌面上一轮残留提示（按服务端语义）
     */
    void sigPlayOk(int roomId,
        int seat,
        const QList<int>& cards,
        int nextSeat,
        const QString& playKind,
        int multiplier,
        bool trickReset,
        int lastPlaySeat,
        const QList<int>& handCounts);

    /**
     * @brief 某个 seat 选择“不出”（广播）
     * @param roomId 房间 id
     * @param seat 选择 pass 的 seat
     * @param nextSeat 下一回合行动者 seat
     * @param trickReset 是否新一轮开始（通常发生在两家连续 pass 后）
     * @param lastPlaySeat 当前桌面最后一次出牌者 seat（用于判断“上家是谁”）
     * @param handCounts 三家剩余手牌数量（长度=3）。若服务端不提供可能为空。
     *
     * 对应服务端消息：
     *  - {"type":"pass_ok","room_id":X,"seat":S,"next_seat":k,"trick_reset":bool,...}
     *
     * UI常见动作：
     *  - seat 桌面显示“不要/Pass”提示图
     *  - 若 trickReset=true：清桌面，下一家可任意出
     */
    void sigPassOk(int roomId,
        int seat,
        int nextSeat,
        bool trickReset,
        int lastPlaySeat,
        const QList<int>& handCounts);

    /**
     * @brief 服务端下发“你的手牌更新”（一般只单播给本人）
     * @param roomId 房间 id
     * @param seat 本人 seat
     * @param hand 最新完整手牌（0~53）
     *
     * 对应服务端消息：
     *  - {"type":"hand_update","room_id":X,"seat":S,"hand":[...]}
     *
     * UI常见动作：
     *  - 用 hand 覆盖刷新自己的手牌（建议“全量覆盖”，避免增量误差）
     *  - 排序/重新布局
     */
    void sigHandUpdate(int roomId, int seat, const QList<int>& hand);

    /**
     * @brief 游戏结算（可能来自 play_ok/pass_ok 内嵌，也可能是独立消息，取决于服务端实现）
     * @param roomId 房间 id
     * @param winnerSeat 获胜者 seat
     * @param landlordSeat 地主 seat
     * @param landlordWin 地主是否获胜
     * @param spring 春天（农民一张没出）/由服务端判定
     * @param antiSpring 反春（地主一张没出）/由服务端判定
     * @param bidScore 最终叫分
     * @param bombCount 炸弹数量（用于倍数计算的统计）
     * @param multiplier 最终倍数
     * @param scoreDelta 本局三家分数变化（长度=3，索引=seat，正负都有可能）
     * @param totalScore 三家累计总分（长度=3，若服务端不提供可能为空；客户端可自行累加）
     *
     * UI常见动作：
     *  - 弹出结算面板（EndingPanel）
     *  - 更新计分板
     *  - 提供“继续游戏/继续匹配”入口
     */
    void sigGameOver(int roomId,
        int winnerSeat,
        int landlordSeat,
        bool landlordWin,
        bool spring,
        bool antiSpring,
        int bidScore,
        int bombCount,
        int multiplier,
        const QList<int>& scoreDelta,
        const QList<int>& totalScore);

    /**
     * @brief 离开房间成功（如果服务端实现了 leave）
     *
     * 对应服务端消息：
     *  - {"type":"leave_ok"}
     *
     * UI常见动作：
     *  - 回到大厅/重新匹配
     */
    void sigLeaveOk();

    /**
     * @brief 离开房间失败
     * @param msg 失败原因
     */
    void sigLeaveFail(const QString& msg);

private:
    // 发送一个 JSON 对象（内部统一出口，避免重复）
    void sendJson(const QJsonObject& obj);                                 // 发送 JSON

    // 解析服务端消息并分发信号
    void handleServerMessage(const QString& text);                         // 处理 WS 文本消息

private:
    QWebSocket m_ws;                                                       // WebSocket 客户端

    // ======================== 轻量“上下文” ========================
    // 服务端失败统一使用 {"type":"error","msg":...}，
    // 因此客户端需要记住“上一条主动请求”来把 error 映射成 join_fail/cancel_fail 等信号。
    enum class LastReq                                                     // 最近一次请求类型
    {
        None,                                                              // 无
        Join,                                                              // join
        CancelMatch,                                                       // cancel_match
        Ready,                                                             // ready
        Call,                                                              // call
        Play,                                                              // play
        Pass,                                                              // pass
        Leave                                                              // leave
    };

    LastReq m_lastReq = LastReq::None;                                     // 默认无
};
