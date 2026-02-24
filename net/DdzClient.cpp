#include "net/DdzClient.h"                                              // 本类头文件

#include <QJsonDocument>                                                  // JSON 文档（序列化/反序列化）
#include <QDebug>                                                         // 调试输出

DdzClient::DdzClient(QObject* parent)
    : QObject(parent)                                                     // QObject 父子对象体系
{
    // 连接成功信号
    connect(&m_ws, &QWebSocket::connected, this, [this]()                 // 连接成功
    {
        emit sigConnected();                                              // 转发给 UI
    });

    // 连接断开信号
    connect(&m_ws, &QWebSocket::disconnected, this, [this]()              // 连接断开
    {
        emit sigDisconnected();                                           // 转发给 UI
    });

    // 收到文本消息
    connect(&m_ws, &QWebSocket::textMessageReceived, this,                // 接收文本
            &DdzClient::handleServerMessage);                             // 交给解析函数

    // 错误信号
    connect(&m_ws, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError)
    {
        emit sigError(m_ws.errorString());                                // 把 Qt 的错误字符串透传给 UI
    });
}

void DdzClient::connectToServer(const QUrl& wsUrl)
{
    // 如果之前已连接，先断开，避免多连接
    if (m_ws.state() == QAbstractSocket::ConnectedState)                  // 若已连接
    {
        m_ws.close();                                                     // 主动关闭
    }

    m_ws.open(wsUrl);                                                     // 发起连接
}

void DdzClient::disconnectFromServer()
{
    m_ws.close();                                                         // 关闭 WS
}

bool DdzClient::isConnected() const
{
    return m_ws.state() == QAbstractSocket::ConnectedState;               // 判断连接态
}

void DdzClient::sendJoin()
{
    m_lastReq = LastReq::Join;                                             // 记录上下文（用于 error 映射）
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "join";                                              // 指令类型
    sendJson(obj);                                                        // 发送
}

void DdzClient::sendCancelMatch()
{
    m_lastReq = LastReq::CancelMatch;                                      // 记录上下文
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "cancel_match";                                      // 取消匹配
    sendJson(obj);                                                        // 发送
}

void DdzClient::sendReady()
{
    m_lastReq = LastReq::Ready;                                            // 记录上下文
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "ready";                                             // 准备
    sendJson(obj);                                                        // 发送
}

void DdzClient::sendCall(int score)
{
    m_lastReq = LastReq::Call;                                             // 记录上下文
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "call";                                              // 叫分/抢分
    obj["score"] = score;                                                // 0/1/2/3
    sendJson(obj);                                                        // 发送
}

void DdzClient::sendPlay(const QList<int>& cardIds)
{
    m_lastReq = LastReq::Play;                                             // 记录上下文
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "play";                                              // 出牌

    QJsonArray arr;                                                       // cards 数组
    for (int id : cardIds)                                                // 遍历每张牌 id
    {
        arr.append(id);                                                   // 追加
    }
    obj["cards"] = arr;                                                  // 写入 JSON

    sendJson(obj);                                                        // 发送
}

void DdzClient::sendPass()
{
    m_lastReq = LastReq::Pass;                                             // 记录上下文
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "pass";                                              // 不出
    sendJson(obj);                                                        // 发送
}

void DdzClient::sendLeave()
{
    m_lastReq = LastReq::Leave;                                            // 记录上下文
    QJsonObject obj;                                                      // 构造 JSON
    obj["type"] = "leave";                                             // 离开房间
    sendJson(obj);                                                        // 发送
}

void DdzClient::sendJson(const QJsonObject& obj)
{
    // 连接未建立时，不发送
    if (!isConnected())                                                   // 未连接
    {
        emit sigError("WebSocket 未连接，无法发送消息");                 // 提示 UI
        return;                                                           // 结束
    }

    QJsonDocument doc(obj);                                               // JSON -> 文档
    const QString text = QString::fromUtf8(doc.toJson(QJsonDocument::Compact)); // 压缩序列化
    m_ws.sendTextMessage(text);                                           // 发送文本
}

static QList<int> toIntList(const QJsonValue& v)                          // JSON 数组 -> QList<int>
{
    QList<int> out;                                                       // 输出
    const QJsonArray arr = v.toArray();                                   // 取数组
    for (const QJsonValue& it : arr)                                      // 遍历
    {
        out.push_back(it.toInt());                                        // 转 int
    }
    return out;                                                           // 返回
}

static QList<qint64> toI64List(const QJsonValue& v)                       // JSON 数组 -> QList<qint64>
{
    QList<qint64> out;                                                    // 输出
    const QJsonArray arr = v.toArray();                                   // 取数组
    for (const QJsonValue& it : arr)                                      // 遍历
    {
        out.push_back(static_cast<qint64>(it.toDouble()));                // JSON number 可能被解析为 double
    }
    return out;                                                           // 返回
}

void DdzClient::handleServerMessage(const QString& text)
{
#ifdef QT_DEBUG
    qDebug().noquote() << "[WS RECV]" << text;
#endif
    // 解析 JSON
    QJsonParseError err;                                                  // 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err); // 解析
    if (err.error != QJsonParseError::NoError || !doc.isObject())         // 不是合法 JSON
    {
        emit sigError("收到非法 JSON：" + err.errorString());            // 报错
        return;                                                           // 结束
    }

    const QJsonObject obj = doc.object();                                 // 取对象
    const QString type = obj.value("type").toString();                  // 消息类型

    // =================================================================
    // ✅ 统一错误：服务端阶段4之后改为使用 {"type":"error","msg":...}应该
    // 我们用 m_lastReq 把它映射回 join_fail / cancel_fail / ready_fail。
    // =================================================================
    if (type == "error")                                                // 统一错误
    {
        const QString msg = obj.value("msg").toString();               // 错误信息

        switch (m_lastReq)                                                 // 根据上下文分发
        {
        case LastReq::Join:
            emit sigJoinFail(msg);                                         // join 失败
            break;
        case LastReq::CancelMatch:
            emit sigCancelFail(msg);                                       // cancel 失败
            break;
        case LastReq::Ready:
            emit sigReadyFail(msg);                                        // ready 失败
            break;
        default:
            emit sigError(msg);                                            // 其它错误直接提示
            break;
        }

        m_lastReq = LastReq::None;                                         // 清空上下文
        return;
    }

    // ======================== 鉴权 ========================
    if (type == "authed")                                                // 鉴权成功
    {
        const qint64 uid = static_cast<qint64>(obj.value("user_id").toDouble()); // user_id
        emit sigAuthed(uid);                                              // 通知 UI
        return;                                                           // 结束
    }

    // ======================== 大厅/匹配 ========================
    if (type == "join_ok")                                               // 加入队列成功
    {
        emit sigJoinOk(obj.value("queue_size").toInt());                // 队列大小
        m_lastReq = LastReq::None;                                         // join 完成
        return;                                                           // 结束
    }
    if (type == "join_fail")                                             // 加入队列失败
    {
        emit sigJoinFail(obj.value("msg").toString());                  // 错误信息
        return;                                                           // 结束
    }

    if (type == "cancel_ok")                                             // 取消匹配成功
    {
        emit sigCancelOk();                                               // 通知 UI
        m_lastReq = LastReq::None;                                         // cancel 完成
        return;                                                           // 结束
    }
    if (type == "cancel_fail")                                           // 取消匹配失败
    {
        emit sigCancelFail(obj.value("msg").toString());                // 错误信息
        return;                                                           // 结束
    }

    if (type == "match_found")                                           // 匹配成功
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat   = obj.value("seat").toInt();                   // 座位号 0/1/2
        const qint64 uid = static_cast<qint64>(obj.value("user_id").toDouble()); // user_id
        emit sigMatchFound(roomId, seat, uid);                            // 通知 UI
        return;                                                           // 结束
    }

    if (type == "room_ready")                                            // 房间三人到齐
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const QList<qint64> players = toI64List(obj.value("players"));   // 3 个 user_id
        emit sigRoomReady(roomId, players);                               // 通知 UI
        return;                                                           // 结束
    }

    if (type == "ready_ok")                                              // 准备成功
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat   = obj.value("seat").toInt();                   // 座位号
        emit sigReadyOk(roomId, seat);                                    // 通知 UI
        m_lastReq = LastReq::None;                                         // ready 完成
        return;                                                           // 结束
    }

    // reconnect_ok：服务端会紧接着发送 reconnect_state
    if (type == "reconnect_ok")                                          // 断线重连确认
    {
        return;                                                           // UI 如需恢复局面请看 reconnect_state
    }

    if (type == "ready_fail")                                            // 准备失败
    {
        emit sigReadyFail(obj.value("msg").toString());                 // 错误信息
        return;                                                           // 结束
    }

    // ======================== 断线重连 ========================
    if (type == "reconnect_state")                                       // 服务端下发局面
    {
        emit sigReconnectState(obj);                                      // 原样透传
        return;                                                           // 结束
    }

    // ======================== 发牌 ========================
    if (type == "deal")                                                  // 发牌
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat   = obj.value("seat").toInt();                   // 自己的 seat
        // 兼容不同服务端字段命名：hand/cards、bottom/bottom_cards、hand_counts/handCounts
        const QJsonValue handV = obj.contains("hand") ? obj.value("hand") : obj.value("cards");
        const QJsonValue bottomV = obj.contains("bottom") ? obj.value("bottom") : obj.value("bottom_cards");
        const QJsonValue handCountsV = obj.contains("hand_counts") ? obj.value("hand_counts") : obj.value("handCounts");

        const QList<int> hand  = toIntList(handV);                         // 手牌（本人）
        const QList<int> bottom = toIntList(bottomV);                      // 底牌
        const QList<int> handCounts = toIntList(handCountsV);               // 三人手牌数量

#ifdef QT_DEBUG
        qDebug() << "[WS DEAL] room" << roomId << "seat" << seat
                 << "hand" << hand.size() << "bottom" << bottom.size() << "handCounts" << handCounts.size();
#endif
        emit sigDeal(roomId, seat, hand, bottom, handCounts);             // 通知 UI
        return;                                                           // 结束
    }

    // ======================== 叫分 ========================
    if (type == "call_turn")                                             // 轮到叫分
    {
        emit sigCallTurn(obj.value("room_id").toInt(), obj.value("seat").toInt());
        return;                                                           // 结束
    }

    if (type == "call_ok")                                               // 叫分广播
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat = obj.value("seat").toInt();                     // 谁叫/抢
        const int score = obj.value("score").toInt();                   // 叫分
        const int bestScore = obj.value("best_score").toInt();          // 当前最高
        const int nextSeat = obj.value("next_seat").toInt();            // 下一个
        const bool biddingDone = obj.value("bidding_done").toBool();    // 是否结束
        // landlord_seat / hand_counts 仅在 bidding_done==true 时才会下发
        const int landlordSeat = obj.contains("landlord_seat")
                                 ? obj.value("landlord_seat").toInt()
                                 : -1;                                    // 未确定地主则为 -1
        const QList<int> handCounts = obj.contains("hand_counts")
                                     ? toIntList(obj.value("hand_counts"))
                                     : QList<int>();
        emit sigCallOk(roomId, seat, score, bestScore, nextSeat, biddingDone, landlordSeat, handCounts);
        m_lastReq = LastReq::None;                                         // call 请求已完成（对自己而言）
        return;                                                           // 结束
    }

    if (type == "call_fail")                                             // 叫分失败
    {
        emit sigError("叫分失败：" + obj.value("msg").toString());      // UI 提示
        return;                                                           // 结束
    }

    // ======================== 出牌 ========================
    if (type == "turn")                                                  // 轮到某 seat 出牌
    {
        emit sigTurn(obj.value("room_id").toInt(), obj.value("seat").toInt());
        return;                                                           // 结束
    }

    if (type == "play_ok")                                               // 出牌广播
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat = obj.value("seat").toInt();                     // 出牌者
        const QList<int> cards = toIntList(obj.value("cards"));          // 出牌列表
        const int nextSeat = obj.value("next_seat").toInt();            // 下一个
        // 服务端当前实现未下发 play_kind / multiplier / last_play_seat（仅调试版本可能有）
        const QString playKind = obj.contains("play_kind")
                                ? obj.value("play_kind").toString()
                                : QString();                              // 牌型（可能为空）
        const int multiplier = obj.contains("multiplier")
                               ? obj.value("multiplier").toInt()
                               : 1;                                       // 倍数（缺失则视为 1）
        const bool trickReset = obj.value("trick_reset").toBool();      // 是否回合清空
        const int lastPlaySeat = obj.contains("last_play_seat")
                               ? obj.value("last_play_seat").toInt()
                               : -1;                                      // 最近一次“出牌（非pass）”的 seat
        const QList<int> handCounts = toIntList(obj.value("hand_counts"));
        emit sigPlayOk(roomId, seat, cards, nextSeat, playKind, multiplier, trickReset, lastPlaySeat, handCounts);

        // ✅ game_over 可能内嵌在 play_ok 里（服务端广播结算信息）
        if (obj.value("game_over").toBool())
        {
            const int winnerSeat = obj.value("winner_seat").toInt();
            const int landlordSeat = obj.value("landlord_seat").toInt();
            const bool landlordWin = obj.value("landlord_win").toBool();
            const bool spring = obj.value("spring").toBool();
            const bool antiSpring = obj.value("anti_spring").toBool();
            const int bidScore = obj.value("bid_score").toInt();
            const int bombCount = obj.value("bomb_count").toInt();
            const int mul = obj.value("multiplier").toInt(1);
            const QList<int> scoreDelta = toIntList(obj.value("score_delta"));
            const QList<int> totalScore = obj.contains("total_score") ? toIntList(obj.value("total_score")) : QList<int>();

            emit sigGameOver(roomId, winnerSeat, landlordSeat, landlordWin, spring, antiSpring,
                             bidScore, bombCount, mul, scoreDelta, totalScore);
        }

        m_lastReq = LastReq::None;                                         // play 请求已完成（对自己而言）
        return;                                                           // 结束
    }

    if (type == "play_fail")                                             // 出牌失败
    {
        emit sigError("出牌失败：" + obj.value("msg").toString());      // 提示
        return;                                                           // 结束
    }

    if (type == "pass_ok")                                               // 不出广播
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat = obj.value("seat").toInt();                     // 不出者
        const int nextSeat = obj.value("next_seat").toInt();            // 下一个
        const bool trickReset = obj.value("trick_reset").toBool();      // 是否清空
        const int lastPlaySeat = obj.contains("last_play_seat")
                               ? obj.value("last_play_seat").toInt()
                               : -1;                                      // 最近出牌者（服务端当前实现可能不下发）
        const QList<int> handCounts = toIntList(obj.value("hand_counts"));
        emit sigPassOk(roomId, seat, nextSeat, trickReset, lastPlaySeat, handCounts);

        // ✅ game_over 也可能内嵌在 pass_ok 里
        if (obj.value("game_over").toBool())
        {
            const int winnerSeat = obj.value("winner_seat").toInt();
            const int landlordSeat = obj.value("landlord_seat").toInt();
            const bool landlordWin = obj.value("landlord_win").toBool();
            const bool spring = obj.value("spring").toBool();
            const bool antiSpring = obj.value("anti_spring").toBool();
            const int bidScore = obj.value("bid_score").toInt();
            const int bombCount = obj.value("bomb_count").toInt();
            const int mul = obj.value("multiplier").toInt(1);
            const QList<int> scoreDelta = toIntList(obj.value("score_delta"));
            const QList<int> totalScore = obj.contains("total_score") ? toIntList(obj.value("total_score")) : QList<int>();

            emit sigGameOver(roomId, winnerSeat, landlordSeat, landlordWin, spring, antiSpring,
                             bidScore, bombCount, mul, scoreDelta, totalScore);
        }

        m_lastReq = LastReq::None;                                         // pass 请求已完成（对自己而言）
        return;                                                           // 结束
    }

    if (type == "pass_fail")                                             // 不出失败
    {
        emit sigError("不出失败：" + obj.value("msg").toString());      // 提示
        return;                                                           // 结束
    }

    if (type == "hand_update")                                           // 手牌更新（只发给本人）
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int seat = obj.value("seat").toInt();                     // seat
        const QList<int> hand = toIntList(obj.value("hand"));           // 新手牌
        emit sigHandUpdate(roomId, seat, hand);                           // 通知 UI
        return;                                                           // 结束
    }

    // ======================== 结算 ========================
    if (type == "game_over")                                             // 游戏结束
    {
        const int roomId = obj.value("room_id").toInt();                // 房间号
        const int winnerSeat = obj.value("winner_seat").toInt();        // 胜者 seat
        const int landlordSeat = obj.value("landlord_seat").toInt();    // 地主 seat
        const bool landlordWin = obj.value("landlord_win").toBool();    // 地主是否胜
        const bool spring = obj.value("spring").toBool();               // 春天
        const bool antiSpring = obj.value("anti_spring").toBool();      // 反春
        const int bidScore = obj.value("bid_score").toInt();            // 叫分
        const int bombCount = obj.value("bomb_count").toInt();          // 炸弹数
        const int multiplier = obj.value("multiplier").toInt();         // 倍数

        const QList<int> scoreDelta = toIntList(obj.value("score_delta"));
        const QList<int> totalScore = toIntList(obj.value("total_score"));

        emit sigGameOver(roomId, winnerSeat, landlordSeat, landlordWin, spring, antiSpring,
                         bidScore, bombCount, multiplier, scoreDelta, totalScore);
        return;                                                           // 结束
    }

    // ======================== 离开房间 ========================
    if (type == "leave_ok")                                              // 离开成功
    {
        emit sigLeaveOk();                                                // 通知 UI
        return;                                                           // 结束
    }

    if (type == "leave_fail")                                            // 离开失败
    {
        emit sigLeaveFail(obj.value("msg").toString());                 // 提示
        return;                                                           // 结束
    }

    // ======================== 兜底：未知消息 ========================
    emit sigError("未知消息类型：" + type);                               // 记录未知
#ifdef QT_DEBUG
    qDebug().noquote() << "[WS UNKNOWN]" << type << text;
#endif
}
