#include "GamePannel.h"                                   // 主窗口声明

#include <QUrl>                                             // URL
#include <QUrlQuery>                                        // URL 参数
#include <QMessageBox>                                      // 弹窗
#include <QStatusBar>                                       // 状态栏

// ============================================================================
// GamePanelProcess.cpp
// ----------------------------------------------------------------------------
// ✅ 联机版“流程控制”文件
//
// 单机版的流程由 GameControl 驱动（发牌/叫分/出牌/结算）。
// 联机版改为：
//   - 流程由服务端消息驱动
//   - 客户端只负责 UI 状态机 + 动画 + 本地预检
// ============================================================================

// ============================= 网络初始化 =============================
void GamePannel::initNetwork()
{
    // 1) 创建网络客户端（WebSocket）
    this->m_client = new DdzClient(this);                                      // 绑定父对象，自动释放

    // 2) 连接基本状态信号
    connect(this->m_client, &DdzClient::sigConnected, this, [=]()
    {
        this->statusBar()->showMessage("WebSocket 已连接，等待鉴权...");      // 状态栏提示
    });

    connect(this->m_client, &DdzClient::sigAuthed, this, [=](qint64 userId)
    {
        this->m_userId = userId;
        this->statusBar()->showMessage(QString("鉴权成功：user_id=%1").arg(userId)); // 提示
    });

    connect(this->m_client, &DdzClient::sigDisconnected, this, [=]()
    {
        this->statusBar()->showMessage("WebSocket 已断开");                   // 提示
        QMessageBox::warning(this, "断线", "与服务器连接已断开，请重新登录/重启客户端。");
        this->setState(GameState::Lobby);                                      // 回到大厅
    });

    connect(this->m_client, &DdzClient::sigError, this, [=](const QString& err)
    {
        this->statusBar()->showMessage(QString("网络错误：%1").arg(err));     // 提示
    });

    // ============================= 房间/匹配流程 =============================

    // join_ok：加入匹配队列成功
    connect(this->m_client, &DdzClient::sigJoinOk, this, [=](int queueSize)
    {
        Q_UNUSED(queueSize);
        this->statusBar()->showMessage("已加入匹配队列...");                 // 提示
    });

    // cancel_ok：取消匹配
    connect(this->m_client, &DdzClient::sigCancelOk, this, [=]()
    {
        this->statusBar()->showMessage("已取消匹配");                         // 提示
        this->setState(GameState::Lobby);                                      // 回大厅
    });

    // match_found：匹配成功，拿到 room_id + seat
    connect(this->m_client, &DdzClient::sigMatchFound, this, [=](int roomId, int seat, qint64 userId)
    {
        Q_UNUSED(userId);
        this->m_roomId = roomId;                                               // 保存 room_id
        this->m_selfSeat = seat;                                               // 保存自己的 seat

        // ✅ seat -> UI 的映射：
        //   UI 顺序固定：0=左，1=我，2=右
        //   我在哪个 seat 由服务端决定（0/1/2），因此需要动态映射。
        this->m_seatToPlayer.clear();                                          // 清空映射
        this->m_seatToPlayer[this->m_selfSeat] = this->m_me;                   // 自己
        this->m_seatToPlayer[this->leftSeat()] = this->m_playerList[0];        // 左对手
        this->m_seatToPlayer[this->rightSeat()] = this->m_playerList[2];       // 右对手

        this->statusBar()->showMessage(QString("匹配成功：room=%1 seat=%2").arg(roomId).arg(seat));

        // 匹配成功后，进入“等待准备”状态
        this->setState(GameState::WaitingReady);                               // 显示准备按钮
    });

    // room_ready：房间已经创建，包含 3 个 user_id
    connect(this->m_client, &DdzClient::sigRoomReady, this, [=](int roomId, const QList<qint64>& players)
    {
        Q_UNUSED(roomId);

        // 保存 seat->uid
        this->m_seatToUserId.clear();                                          // 清空
        for (int i = 0; i < players.size() && i < 3; ++i)
        {
            this->m_seatToUserId[i] = players[i];                              // seat=i
        }

        // 更新显示名称（UI 仍然保持：左 / 我 / 右）
        for (auto it = this->m_seatToPlayer.begin(); it != this->m_seatToPlayer.end(); ++it)
        {
            const int seat = it.key();                                         // seat
            Player* p = it.value();                                            // Player*

            const qint64 uid = this->m_seatToUserId.value(seat, -1);           // 取 uid
            if (p == this->m_me)
            {
                // 我：优先显示登录用户名
                p->setName(this->m_username.isEmpty() ? QString("玩家%1").arg(uid) : this->m_username);
            }
            else
            {
                p->setName(QString("玩家%1").arg(uid));                     // 对手：玩家+uid
            }

            // 用 uid 奇偶设置一个稳定的性别（用于语音）
            if (uid % 2 == 0)
            {
                p->setGender(Player::Gender::Male);
            }
            else
            {
                p->setGender(Player::Gender::Female);
            }
        }

        this->statusBar()->showMessage("房间已就绪，请点击准备");              // 提示

        // 确保处于“准备页”
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::ReadyPage);         // 显示准备按钮
    });

    // ready_ok：有人准备（含 seat）
    connect(this->m_client, &DdzClient::sigReadyOk, this, [=](int roomId, int seat)
    {
        Q_UNUSED(roomId);
        Player* p = this->playerFromSeat(seat);                                // seat -> Player
        if (!p)
        {
            return;
        }

        // 用 infoLabel 显示“已准备”（资源里没有 ready 图片，因此直接用文字）
        QLabel* info = this->m_playerContextMap[p].infoLabel;                 // 该玩家提示 QLabel
        if (!info)
        {
            return;
        }

        info->setAlignment(Qt::AlignCenter);
        info->setText(QString());                                              // 确保不显示文字
        info->setStyleSheet(QString());                                        // 清理样式
        info->setFixedSize(160, 98);

        // 居中显示在该玩家的出牌区域
        const QRect r = this->m_playerContextMap[p].playAreaRect;
        info->move(r.left() + (r.width() - info->width()) / 2,
                   r.top() + (r.height() - info->height()) / 2);

        // 缩放图片以适应 160x98，避免只显示左上角一小块
        const QPixmap pix(":/Animation/images/ready.png");
        info->setPixmap(pix.scaled(info->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        info->show();                                                         // 显示

        this->statusBar()->showMessage(QString("seat %1 已准备").arg(seat));
    });

    // ============================= 发牌/叫分/出牌 =============================

    // deal：下发手牌（仅自己的 17 张）+ bottom(3)
    connect(this->m_client, &DdzClient::sigDeal, this, [=](qint64 roomId, int seat,
                                                          const QList<int>& hand,
                                                          const QList<int>& bottom,
                                                          const QList<int>& handCounts)
    {
        Q_UNUSED(roomId);
        Q_UNUSED(seat);

        // 进入发牌阶段
        this->setState(GameState::Dealing);                                   // 状态

        // 1) 重置整局 UI（清牌/清提示/清选择/清台面）
        this->resetRoundUi();                                                 // 清理

        // 2) 记录“我”的 17 张牌（用于发牌逐张展示）
        this->m_myDealCards.clear();                                          // 清空
        for (int id : hand)
        {
            this->m_myDealCards.push_back(this->cardFromServerId(id));        // 转本地 Card
        }
        this->m_myDealIndex = 0;                                              // 当前发到第几张

        // 3) 记录底牌
        this->m_bottomCards.clear();                                          // 清空
        for (int id : bottom)
        {
            this->m_bottomCards.push_back(this->cardFromServerId(id));        // 转 Card
        }

        // 4) 预先把底牌面板绑定卡牌（先背面显示，后续再翻面）
        this->prepareBottomCardPanels();                                      // 绑定 front 图

        // 5) 初始化对手手牌数 = 0（发牌过程中逐渐 +1）
        this->setOpponentHandCount(this->leftSeat(), 0);                      // 左=0
        this->setOpponentHandCount(this->rightSeat(), 0);                     // 右=0

        // 6) 发牌动画启动
        this->m_dealStep = 0;                                                 // 已发出的牌数
        this->m_inDealAnim = true;                                            // 标记：发牌动画中

        // 显示中心牌堆
        this->m_baseCardPanel->show();                                        // 中心牌堆

        //发牌背景音
		this->m_bgm->dispatchMusic();									    // 发牌音乐

        // 开始逐张发牌动画
        this->startDealCardAnimation();                                       // 动画

        this->statusBar()->showMessage("开始发牌...");                      // 提示
    });

    // call_turn：轮到某 seat 叫分/抢分
    connect(this->m_client, &DdzClient::sigCallTurn, this, [=](int roomId, int seat)
    {
        Q_UNUSED(roomId);

        // 若仍在发牌动画中：先缓存，等动画结束再处理
        if (this->m_inDealAnim || this->m_inLordAnim)
        {
            this->m_pendingTurnAfterAnim = true;                              // 标记
            this->m_pendingTurnSeat = seat;                                   // 暂存 seat
            this->m_pendingTurnIsPlay = false;                                // 这是叫分回合
            return;
        }

        this->setState(GameState::Bidding);                                   // 进入叫分阶段

        this->m_currentTurnSeat = seat;                                       // 当前回合 seat

        // 我回合：显示叫分按钮
        if (seat == this->m_selfSeat)
        {
            const bool firstCall = (this->m_bidActionCount == 0);             // 是否第一轮叫分
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::CallAndGrabPage); // 叫分页
            this->ui.buttonGroup->setCurrentBet(this->m_bestBid, firstCall);  // 根据最高分隐藏按钮
        }
        else
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);     // 对手回合不显示按钮
        }

        this->statusBar()->showMessage(QString("轮到 seat %1 叫分").arg(seat));
    });

    // call_ok：某 seat 叫分结果
    connect(this->m_client, &DdzClient::sigCallOk, this, [=](int roomId,
                                                           int seat,
                                                           int score,
                                                           int bestScore,
                                                           int nextSeat,
                                                           bool biddingDone,
                                                           int landlordSeat,
                                                           const QList<int>& handCounts)
    {
        Q_UNUSED(roomId);
        // 记录最高分
        this->m_bestBid = bestScore;                                          // 更新最高分

        // ✅ “第一轮”叫分只发生在第一个出价的人
        const bool firstCall = (this->m_bidActionCount == 0);                 // 仅第一次为 true
        this->m_bidActionCount++;                                             // 计数++

        // UI：显示该玩家叫分/抢分提示 + 动画 + 语音
        Player* p = this->playerFromSeat(seat);                               // seat->Player
        if (p)
        {
            this->onPlayerGrabLordBet(p, score, firstCall);                   // 复用 UI/语音
        }

        // biddingDone：叫分结束，确定地主
        if (biddingDone)
        {
            this->m_landlordSeat = landlordSeat;                              // 保存地主 seat

            // 更新三家手牌数量（服务端此时会给出 20/17/17）
            //if (handCounts.size() == 3)
            //{
            //    // 左右对手用背面牌堆数量显示
            //    this->setOpponentHandCount(this->leftSeat(),  handCounts[this->leftSeat()]);
            //    this->setOpponentHandCount(this->rightSeat(), handCounts[this->rightSeat()]);
            //}

            // 播放“叫分结束/地主确定”动画：地主牌飞向地主手牌
            this->m_inLordAnim = true;                                        // 标记：地主牌动画中
            QTimer::singleShot(1000, this, [=]()
                {
                    this->startLordToHandAnimation();                                 // 动画
                });

        }

        // 更新下一回合 seat（仅用于提示，真实回合由 turn/call_turn 再决定）
        this->m_currentTurnSeat = nextSeat;                                   // 记录
    });

    // hand_update：推送“我”的手牌更新
    connect(this->m_client, &DdzClient::sigHandUpdate, this, [=](int roomId, int seat, const QList<int>& newHand)
    {
        Q_UNUSED(roomId);
        // 只有我的手牌会推送给我（服务器策略），但这里仍做 seat 判断
        if (seat != this->m_selfSeat)
        {
            return;
        }

        // 清空并重建我的手牌
        this->m_me->clearHandCards();                                         // 清空

        for (int id : newHand)
        {
            Card c = this->cardFromServerId(id);                              // 转 Card
            this->m_me->storeDealCard(c);                                     // 存入玩家数据

            // 将该牌面板归属为我（便于选牌判断）
            if (this->m_cardMap.contains(c))
            {
                this->m_cardMap[c]->setOwner(this->m_me);                    // 归属
            }
        }

        // 清理选中状态（防止“已出牌仍保持选中”）
        for (auto cp : this->m_selectedCardSet)
        {
            cp->setSelected(false);
        }
        this->m_selectedCardSet.clear();                                     // 清空

        // 刷新我的手牌显示
        this->updateHandCardsPanel(this->m_me);                               // 刷新
    });

    // turn：轮到某 seat 出牌
    connect(this->m_client, &DdzClient::sigTurn, this, [=](int roomId, int seat)
    {
        Q_UNUSED(roomId);
        // 若仍在动画：缓存
        if (this->m_inDealAnim || this->m_inLordAnim)
        {
            this->m_pendingTurnAfterAnim = true;                              // 标记
            this->m_pendingTurnSeat = seat;                                   // 暂存 seat
            this->m_pendingTurnIsPlay = true;                                 // 这是出牌回合
            return;
        }

        // 进入 Playing 阶段
        this->setState(GameState::Playing);                                   // 状态

        // 更新当前回合 seat
        this->m_currentTurnSeat = seat;                                       // 记录

        // ✅ 根据“上一手是否存在”推导 can_pass
        //   - m_pendingSeat == -1：台面为空（先手），不能不出
        //   - m_pendingSeat == seat：自己是上一手玩家（新一轮先手），不能不出
        //   - 其余：可以不出
        this->m_turnCanPass = (this->m_pendingSeat != -1 && this->m_pendingSeat != seat);

        // 为所有玩家设置 pending（用于 UI 判断先手/后手语音）
        Player* pendingPlayer = (this->m_pendingSeat >= 0) ? this->playerFromSeat(this->m_pendingSeat) : nullptr;
        for (Player* p : this->m_playerList)
        {
            p->setPending(this->m_pendingCards, pendingPlayer);              // 同步 pending
        }

        // 我回合：显示出牌按钮
        if (seat == this->m_selfSeat)
        {
            if (this->m_turnCanPass)
            {
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::PlayAndRefusePage); // 出牌/不出
            }
            else
            {
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::OnlyPlayCardsPage); // 只能出牌
            }

            // 启动倒计时（两种情况都启动）
            if (this->m_userTicking)
            {
                this->m_userTicking->startTicking();                         // 启动
            }
        }
        else
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);     // 对手回合
        }

        this->statusBar()->showMessage(QString("轮到 seat %1 出牌").arg(seat));
    });

    // play_ok：某 seat 出牌成功
    connect(this->m_client, &DdzClient::sigPlayOk, this, [=](int roomId,
                                                            int seat,
                                                            const QList<int>& cards,
                                                            int nextSeat,
                                                            const QString& playKind,
                                                            int multiplier,
                                                            bool trickReset,
                                                            int lastPlaySeat,
                                                            const QList<int>& handCounts)
    {
        Q_UNUSED(roomId);
        Q_UNUSED(nextSeat);
        Q_UNUSED(playKind);
        Q_UNUSED(multiplier);
        Q_UNUSED(lastPlaySeat);

        // 1) 若 trickReset：清台（上一轮结束）
        if (trickReset)
        {
            for (Player* p : this->m_playerList)
            {
                // 隐藏该玩家上一手牌
                QVector<Card> last = this->m_playerContextMap[p].lastPlayCards.toOrderlyList();
                for (int i = 0; i < last.size(); ++i)
                {
                    if (this->m_cardMap.contains(last[i]))
                    {
                        this->m_cardMap[last[i]]->hide();                   // 隐藏
                    }
                }
                this->m_playerContextMap[p].lastPlayCards.clear();          // 清空记录
            }
            this->m_pendingSeat = -1;                                       // 清 pending
            this->m_pendingCards.clear();                                   // 清 pending
        }

        // 2) 组装 Cards
        Cards playCards;                                                     // 本次出牌
        for (int id : cards)
        {
            Card c = this->cardFromServerId(id);                              // 转 Card
            playCards.add(c);                                                 // 加入

            // 将该牌面板“归属”给该 seat（更符合逻辑）
            Player* owner = this->playerFromSeat(seat);
            if (owner && this->m_cardMap.contains(c))
            {
                this->m_cardMap[c]->setOwner(owner);
            }
        }

        // 3) 更新 pending
        this->m_pendingSeat = seat;                                           // 记录上一手玩家
        this->m_pendingCards = playCards;                                     // 记录上一手牌

        // 4) 触发 UI 出牌响应（复用单机逻辑：Player::playCards 会 emit sigPlayCards）
        Player* p = this->playerFromSeat(seat);                               // seat->Player
        if (p)
        {
            p->playCards(playCards);                                          // 触发 UI 更新
        }

        // 5) 更新手牌数量（对手用背面堆叠）
        if (handCounts.size() == 3)
        {
            this->setOpponentHandCount(this->leftSeat(),  handCounts[this->leftSeat()]);
            this->setOpponentHandCount(this->rightSeat(), handCounts[this->rightSeat()]);
        }
    });

    // pass_ok：某 seat 不出
    connect(this->m_client, &DdzClient::sigPassOk, this, [=](int roomId,
                                                            int seat,
                                                            int nextSeat,
                                                            bool trickReset,
                                                            int lastPlaySeat,
                                                            const QList<int>& handCounts)
    {
        Q_UNUSED(roomId);
        Q_UNUSED(nextSeat);
        Q_UNUSED(lastPlaySeat);

        // trickReset：所有人都 pass，清台
        if (trickReset)
        {
            for (Player* p : this->m_playerList)
            {
                QVector<Card> last = this->m_playerContextMap[p].lastPlayCards.toOrderlyList();
                for (int i = 0; i < last.size(); ++i)
                {
                    if (this->m_cardMap.contains(last[i]))
                    {
                        this->m_cardMap[last[i]]->hide();                   // 隐藏
                    }
                }
                this->m_playerContextMap[p].lastPlayCards.clear();          // 清空
            }

            this->m_pendingSeat = -1;                                        // 台面清空
            this->m_pendingCards.clear();                                    // 台面清空
        }

        // 触发 UI “不出”提示（传空 Cards）
        Player* p = this->playerFromSeat(seat);
        if (p)
        {
            Cards empty;                                                     // 空牌
            p->playCards(empty);                                             // emit sigPlayCards(empty)
        }

        // 更新对手手牌数量
        if (handCounts.size() == 3)
        {
            this->setOpponentHandCount(this->leftSeat(),  handCounts[this->leftSeat()]);
            this->setOpponentHandCount(this->rightSeat(), handCounts[this->rightSeat()]);
        }
    });

    // game_over：最终结算
    connect(this->m_client, &DdzClient::sigGameOver, this, [=](int roomId,
                                                             int winnerSeat,
                                                             int landlordSeat,
                                                             bool landlordWin,
                                                             bool spring,
                                                             bool antiSpring,
                                                             int bidScore,
                                                             int bombCount,
                                                             int multiplier,
                                                             const QList<int>& scoreDelta,
                                                             const QList<int>& totalScore)
    {
        Q_UNUSED(roomId);
        Q_UNUSED(landlordWin);
        Q_UNUSED(multiplier);
        Q_UNUSED(bidScore);
        Q_UNUSED(bombCount);
        Q_UNUSED(spring);
        Q_UNUSED(antiSpring);
        Q_UNUSED(totalScore);

        // 记录地主 seat
        this->m_landlordSeat = landlordSeat;                                 // 保存

        // 更新累计分数（scoreDelta 是每局增量）
        if (scoreDelta.size() == 3)
        {
            for (int seat = 0; seat < 3; ++seat)
            {
                Player* p = this->playerFromSeat(seat);                      // seat->Player
                if (!p)
                {
                    continue;
                }
                p->setScore(p->getScore() + scoreDelta[seat]);               // 累加
            }
        }

        // 刷新分数面板
        this->updatePlayerScores();                                          // 更新 UI

        // 停止倒计时
        if (this->m_userTicking)
        {
            this->m_userTicking->stopTicking();                              // 停止
        }

        // 结束音乐
        this->m_lastWinnerSeat = winnerSeat;                                 // 保存赢家 seat

        const bool isWin = (winnerSeat == this->m_selfSeat);                 // 我是否胜利
        if (this->m_bgm)
        {
            this->m_bgm->stopBGM();                                          // 停止背景
            this->m_bgm->endMusic(isWin);                                    // 结算音效
        }

        // 显示结算面板（继续游戏=再次匹配）
        this->showEndingPanel();                                            // 弹面板

        this->statusBar()->showMessage("游戏结束");                         // 提示
    });

    // 3) 发起 WebSocket 连接
    QUrl wsUrl;                                                             // ws URL
    wsUrl.setScheme("ws");                                                // ws://
    wsUrl.setHost(this->m_host);                                            // host
    wsUrl.setPort(this->m_port);                                            // port
    wsUrl.setPath("/ws");                                                 // /ws

    QUrlQuery q;                                                            // query
    q.addQueryItem("token", this->m_token);                                // token
    wsUrl.setQuery(q);                                                      // 写入 query

    this->m_client->connectToServer(wsUrl);                                 // 连接
}

// ============================= 状态切换 =============================
void GamePannel::setState(GameState s)
{
    this->m_state = s;                                                       // 保存状态

    switch (s)
    {
    case GameState::Lobby:                                                   // 大厅
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::StartGamePage);    // 显示开始页
        this->ui.buttonGroup->setMatchMode(false);                           // “开始匹配”
        break;
    case GameState::Matching:                                                // 匹配中
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::StartGamePage);    // 仍是开始页
        this->ui.buttonGroup->setMatchMode(true);                            // “取消匹配”
        break;
    case GameState::WaitingReady:                                            // 等待准备
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::ReadyPage);        // 准备页
        break;
    case GameState::Dealing:                                                 // 发牌
    case GameState::Bidding:                                                 // 叫分
    case GameState::Playing:                                                 // 出牌
    case GameState::Finished:                                                // 结算
    default:
        // 其他状态的按钮显示由具体消息驱动（turn/call_turn）
        break;
    }
}

// ============================= seat <-> Player =============================
Player* GamePannel::playerFromSeat(int seat) const
{
    return this->m_seatToPlayer.value(seat, nullptr);                        // QHash 查找
}

int GamePannel::seatFromPlayer(Player* p) const
{
    for (auto it = this->m_seatToPlayer.begin(); it != this->m_seatToPlayer.end(); ++it)
    {
        if (it.value() == p)
        {
            return it.key();                                                 // 找到
        }
    }
    return -1;                                                               // 未找到
}

int GamePannel::uiIndexFromSeat(int seat) const
{
    // UI 固定：左=0 我=1 右=2
    if (seat == this->leftSeat())
    {
        return 0;
    }
    if (seat == this->m_selfSeat)
    {
        return 1;
    }
    if (seat == this->rightSeat())
    {
        return 2;
    }
    return -1;
}

int GamePannel::leftSeat() const
{
    // 左对手 = (self - 1 + 3) % 3
    return (this->m_selfSeat + 2) % 3;                                       // 取模
}

int GamePannel::rightSeat() const
{
    // 右对手 = (self + 1) % 3
    return (this->m_selfSeat + 1) % 3;                                       // 取模
}

// ============================= card_id <-> Card =============================
Card GamePannel::cardFromServerId(int id) const
{
    // 52/53：大小王
    if (id == 52)
    {
        return Card(Card::Suit_end, Card::Card_Joker);
    }
    if (id == 53)
    {
        return Card(Card::Suit_end, Card::Card_BigJoker);
    }

    // 0..51：suit(0..3) + rank(0..12)
    const int suit = id / 13;                                                // 0..3
    const int rank = id % 13;                                                // 0..12(3..2)

    // suit 映射（服务端：0=Spades 1=Hearts 2=Diamonds 3=Clubs）
    Card::CardSuit cs = Card::Suit_end;                                      // 默认
    switch (suit)
    {
    case 0: cs = Card::Spades;   break;                                      // 黑桃
    case 1: cs = Card::Hearts;   break;                                      // 红桃
    case 2: cs = Card::Diamonds; break;                                      // 方块
    case 3: cs = Card::Clubs;    break;                                      // 梅花
    default: cs = Card::Suit_end; break;
    }

    // rank 映射：0->3 ... 12->2
    Card::CardPoint cp = static_cast<Card::CardPoint>(rank + 1);             // enum: Card_3=1

    return Card(cs, cp);                                                     // 构造
}

int GamePannel::serverIdFromCard(const Card& c) const
{
    // 大小王
    if (c.getPoint() == Card::Card_Joker)
    {
        return 52;
    }
    if (c.getPoint() == Card::Card_BigJoker)
    {
        return 53;
    }

    // rank
    const int rank = static_cast<int>(c.getPoint()) - 1;                     // Card_3=1 -> 0

    // suit 反向映射
    int suit = 0;                                                            // 0..3
    switch (c.getSuit())
    {
    case Card::Spades:   suit = 0; break;                                    // 黑桃
    case Card::Hearts:   suit = 1; break;                                    // 红桃
    case Card::Diamonds: suit = 2; break;                                    // 方块
    case Card::Clubs:    suit = 3; break;                                    // 梅花
    default: suit = 0; break;
    }

    return suit * 13 + rank;                                                 // 合成 id
}

// ============================= 清理整局 UI（开局/重开用） =============================
void GamePannel::resetRoundUi()
{
    // 1) 清理所有卡牌面板（54 张）
    for (auto it = this->m_cardMap.begin(); it != this->m_cardMap.end(); ++it)
    {
        CardPanel* cp = it.value();                                          // 面板
        cp->setSelected(false);                                              // 取消选中
        cp->setFrontSide(true);                                              // 默认正面（之后按玩家再调整）
        cp->hide();                                                         // 隐藏
        cp->setOwner(nullptr);                                              // 清归属
    }

    // 2) 清理底牌面板
    for (auto* cp : this->m_lordCardPanelList)
    {
        cp->setFrontSide(false);                                             // 背面
        cp->hide();                                                         // 隐藏
    }

    // 3) 清理台面出牌
    for (Player* p : this->m_playerList)
    {
        // 隐藏提示
        this->m_playerContextMap[p].infoLabel->hide();                       // 隐藏
        this->m_playerContextMap[p].infoLabel->setText("");                // 清文字

        // 隐藏头像
        this->m_playerContextMap[p].roleImage->hide();                       // 隐藏

        // 清台面记录
        this->m_playerContextMap[p].lastPlayCards.clear();                   // 清空

        // 清手牌数据
        p->clearHandCards();                                                 // 清空
    }

    // 4) 清理对手背面牌堆
    for (auto* cp : this->m_leftBackPanels)
    {
        cp->deleteLater();                                                   // 延迟销毁
    }
    for (auto* cp : this->m_rightBackPanels)
    {
        cp->deleteLater();                                                   // 延迟销毁
    }
    this->m_leftBackPanels.clear();                                          // 清空
    this->m_rightBackPanels.clear();                                         // 清空

    // 5) 清理选中集合
    this->m_selectedCardSet.clear();                                         // 清空

    // 6) 清理 pending
    this->m_pendingSeat = -1;                                                // 无上一手
    this->m_pendingCards.clear();                                            // 空

    // 7) 叫分状态重置
    this->m_bestBid = 0;                                                     // 最高分=0
    this->m_bidActionCount = 0;                                              // 叫分动作计数

    // 8) 回合标记
    this->m_currentTurnSeat = -1;                                            // 未开始
    this->m_turnCanPass = false;                                             // 默认不能不出

    // 9) base card
    this->m_baseCardPanel->show();                                           // 显示中心牌堆
}


// ============================= 动画结束后处理缓存的回合消息 =============================
void GamePannel::applyPendingTurnAfterAnim()
{
    if (!this->m_pendingTurnAfterAnim)                                     // 没有缓存
    {
        return;
    }

    // 清除标记（避免递归/重复）
    const int seat = this->m_pendingTurnSeat;                               // 取 seat
    const bool isPlay = this->m_pendingTurnIsPlay;                          // 取类型
    this->m_pendingTurnAfterAnim = false;                                   // 清标记

    if (!isPlay)
    {
        // ======================== 叫分回合 ========================
        this->setState(GameState::Bidding);                                 // 切到叫分
        this->m_currentTurnSeat = seat;                                     // 当前 seat

        if (seat == this->m_selfSeat)                                       // 我回合
        {
            const bool firstCall = (this->m_bidActionCount == 0);           // 第一轮？
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::CallAndGrabPage);
            this->ui.buttonGroup->setCurrentBet(this->m_bestBid, firstCall);
        }
        else
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
        }
        return;
    }

    // ======================== 出牌回合 ========================
    this->setState(GameState::Playing);                                     // 出牌阶段
    this->m_currentTurnSeat = seat;                                         // 当前 seat

    this->m_turnCanPass = (this->m_pendingSeat != -1 && this->m_pendingSeat != seat); // 推导是否可不出

    Player* pendingPlayer = (this->m_pendingSeat >= 0) ? this->playerFromSeat(this->m_pendingSeat) : nullptr;
    for (Player* p : this->m_playerList)
    {
        p->setPending(this->m_pendingCards, pendingPlayer);
    }

    if (seat == this->m_selfSeat)
    {
        if (this->m_turnCanPass)
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::PlayAndRefusePage);
        }
        else
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::OnlyPlayCardsPage);
        }

        if (this->m_userTicking)
        {
            this->m_userTicking->startTicking();
        }
    }
    else
    {
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
    }
}
