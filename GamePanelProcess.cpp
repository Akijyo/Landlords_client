#include "GamePannel.h"

#include <QUrl>
#include <QUrlQuery>
#include <QMessageBox>
#include <QStatusBar>

// ============================================================================
// GamePanelProcess.cpp
// ----------------------------------------------------------------------------
// ✅ 联机版“流程控制”文件

// 单机版的流程由 GameControl 驱动（发牌/叫分/出牌/结算）。
// 联机版改为：
// - 流程由服务端消息驱动
// - 客户端只负责 UI 状态机 + 动画 + 本地预检
// ============================================================================

// ============================= 网络初始化 =============================

// [函数说明]
// - 签名：void GamePannel::initNetwork()
// - 作用：初始化 Network 相关组件/数据
void GamePannel::initNetwork()
{
    // 1) 创建网络客户端（WebSocket）
    this->m_client = new DdzClient(this);  // 绑定父对象，自动释放

    // 2) 连接基本状态信号

    connect(this->m_client, &DdzClient::sigConnected, this, [=]()
        {
            this->statusBar()->showMessage("WebSocket 已连接，等待鉴权...");
        });


    connect(this->m_client, &DdzClient::sigAuthed, this, [=](qint64 userId)
        {
            this->m_userId = userId;
            this->statusBar()->showMessage(QString("鉴权成功：user_id=%1").arg(userId));
            // ✅ 自动重连场景：鉴权成功后自动 join 拉取 reconnect_state 快照恢复现场
            if (this->m_waitMode == WaitMode::LocalReconnecting && this->m_needAutoRejoin)
            {
                this->m_client->sendJoin();  // join：服务端会识别是否为 reconnect
            }
            // Lobby 断线重连：鉴权成功即可解除遮罩
            if (this->m_waitMode == WaitMode::LocalReconnecting && !this->m_needAutoRejoin)
            {
                this->stopAutoReconnect();
                this->leaveWait(WaitMode::LocalReconnecting);
                this->setState(GameState::Lobby);
            }
        });


    connect(this->m_client, &DdzClient::sigDisconnected, this, [=]()
        {
            this->statusBar()->showMessage("WebSocket 已断开");

            // ✅ 断线时立即停止倒计时（避免本地继续走 timeout）
            if (this->m_userTicking)
            {
                this->m_userTicking->stopTicking();
            }

            // ✅ 断线发生在“匹配/房间/对局”阶段：自动重连；Lobby 阶段只提示重连但不自动 join
            const bool needRejoin = (this->m_state != GameState::Lobby);

            if (needRejoin)
            {
                // 断线发生在房间/对局中：进入全局等待，重连成功后自动 join 拉快照恢复现场
                this->m_needAutoRejoin = true;
                this->enterWait(WaitMode::LocalReconnecting, this->m_selfSeat,
                    "网络断开", "对局中断线，正在自动重连并恢复现场…");
            }
            else
            {
                // 大厅断线：只做重连，不自动 join
                this->m_needAutoRejoin = false;
                this->enterWait(WaitMode::LocalReconnecting, this->m_selfSeat,
                    "网络断开", "连接已断开，正在尝试重连…");
            }

            this->startAutoReconnect();  // 启动自动重连循环
        });


    connect(this->m_client, &DdzClient::sigError, this, [=](const QString& err)
        {
            this->statusBar()->showMessage(QString("网络错误：%1").arg(err));
        });

    // ============================= 断线重连：快照恢复 + 在线状态 =============================

    // reconnect_state：服务端下发快照（断线重连恢复现场）

    connect(this->m_client, &DdzClient::sigReconnectState, this, [=](const QJsonObject& st)
        {
            this->restoreFromReconnectState(st);  // 恢复现场

            // 若这是“自己断线自动重连”触发的恢复：停止重连循环并解除遮罩
            if (this->m_waitMode == WaitMode::LocalReconnecting)
            {
                this->stopAutoReconnect();
                this->leaveWait(WaitMode::LocalReconnecting);
            }
        });

    // player_offline/player_online：维护 seat 在线状态，并在“轮到离线玩家行动”时进入全局等待
    connect(this->m_client, &DdzClient::sigPlayerOffline, this,
        [=](int roomId, int seat, qint64 uid, const QString& detail)
        {
            Q_UNUSED(roomId);
            Q_UNUSED(uid);

            this->setSeatOnline(seat, false);

            // 若当前正轮到该 seat 行动（叫分/出牌），则全局等待
            if ((this->m_state == GameState::Bidding || this->m_state == GameState::Playing)
                && this->m_currentTurnSeat == seat)
            {
                this->enterWait(WaitMode::OfflineTurnWaiting, seat,
                    "玩家断线", "轮到对方操作，等待对方重连…");
            }

            this->statusBar()->showMessage(QString("seat %1 离线：%2").arg(seat).arg(detail));
        });

    connect(this->m_client, &DdzClient::sigPlayerOnline, this,
        [=](int roomId, int seat, qint64 uid)
        {
            Q_UNUSED(roomId);
            Q_UNUSED(uid);

            this->setSeatOnline(seat, true);

            // 若我们正因为等待该 seat 而暂停，并且仍轮到他：解除等待
            if (this->m_waitMode == WaitMode::OfflineTurnWaiting
                && this->m_waitSeat == seat
                && this->m_currentTurnSeat == seat)
            {
                this->leaveWait(WaitMode::OfflineTurnWaiting);
            }

            this->statusBar()->showMessage(QString("seat %1 已上线").arg(seat));
        });


    // ============================= 房间/匹配流程 =============================

    // join_ok：加入匹配队列成功

    connect(this->m_client, &DdzClient::sigJoinOk, this, [=](int queueSize)
        {
            Q_UNUSED(queueSize);
            this->statusBar()->showMessage("已加入匹配队列...");

            // ✅ 若这是断线后自动重连恢复到“匹配中”，此时即可解除遮罩
            if (this->m_waitMode == WaitMode::LocalReconnecting)
            {
                this->stopAutoReconnect();
                this->leaveWait(WaitMode::LocalReconnecting);
                this->setState(GameState::Matching);
            }
        });

    // cancel_ok：取消匹配

    connect(this->m_client, &DdzClient::sigCancelOk, this, [=]()
        {
            this->statusBar()->showMessage("已取消匹配");
            this->setState(GameState::Lobby);  // 回大厅
        });

    // match_found：匹配成功，拿到 room_id + seat

    connect(this->m_client, &DdzClient::sigMatchFound, this, [=](int roomId, int seat, qint64 userId)
        {
            Q_UNUSED(userId);
            this->m_roomId = roomId;  // 保存 room_id
            this->m_selfSeat = seat;  // 保存自己的 seat

            // ✅ seat -> UI 的映射：
            // UI 顺序固定：0=左，1=我，2=右
            // 我在哪个 seat 由服务端决定（0/1/2），因此需要动态映射。
            this->m_seatToPlayer.clear();
            this->m_seatToPlayer[this->m_selfSeat] = this->m_me;  // 自己
            this->m_seatToPlayer[this->leftSeat()] = this->m_playerList[0];  // 左对手
            this->m_seatToPlayer[this->rightSeat()] = this->m_playerList[2];  // 右对手

            this->statusBar()->showMessage(QString("匹配成功：room=%1 seat=%2").arg(roomId).arg(seat));

            // 匹配成功后，进入“等待准备”状态
            this->setState(GameState::WaitingReady);
        });

    // room_ready：房间已经创建，包含 3 个 user_id

    connect(this->m_client, &DdzClient::sigRoomReady, this, [=](int roomId, const QList<qint64>& players)
        {
            Q_UNUSED(roomId);

            // 保存 seat->uid
            this->m_seatToUserId.clear();
            for (int i = 0; i < players.size() && i < 3; ++i)
            {
                this->m_seatToUserId[i] = players[i];  // seat=i
            }

            // 更新显示名称（UI 仍然保持：左 / 我 / 右）
            for (auto it = this->m_seatToPlayer.begin(); it != this->m_seatToPlayer.end(); ++it)
            {
                const int seat = it.key();  // seat
                Player* p = it.value();  // Player*

                const qint64 uid = this->m_seatToUserId.value(seat, -1);  // 取 uid
                if (p == this->m_me)
                {
                    // 我：优先显示登录用户名
                    p->setName(this->m_username.isEmpty() ? QString("玩家%1").arg(uid) : this->m_username);
                }
                else
                {
                    p->setName(QString("玩家%1").arg(uid));  // 对手：玩家+uid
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

            this->statusBar()->showMessage("房间已就绪，请点击准备");

            // 确保处于“准备页”
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::ReadyPage);
        });

    // ready_ok：有人准备（含 seat）

    connect(this->m_client, &DdzClient::sigReadyOk, this, [=](int roomId, int seat)
        {
            Q_UNUSED(roomId);
            Player* p = this->playerFromSeat(seat);  // seat -> Player
            if (!p)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }

            // 用 infoLabel 显示“已准备”（资源里没有 ready 图片，因此直接用文字）
            QLabel* info = this->m_playerContextMap[p].infoLabel;  // 该玩家提示 QLabel
            if (!info)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }

            info->setAlignment(Qt::AlignCenter);
            info->setText(QString());
            info->setStyleSheet(QString());  // 清理样式
            info->setFixedSize(160, 98);

            // 居中显示在该玩家的出牌区域
            const QRect r = this->m_playerContextMap[p].playAreaRect;
            info->move(r.left() + (r.width() - info->width()) / 2,
                r.top() + (r.height() - info->height()) / 2);

            // 缩放图片以适应 160x98，避免只显示左上角一小块
            const QPixmap pix(":/Animation/images/ready.png");
            info->setPixmap(pix.scaled(info->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
            info->show();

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
            this->setState(GameState::Dealing);  // 状态

            // 1) 重置整局 UI（清牌/清提示/清选择/清台面）
            this->resetRoundUi();  // 清理

            // 2) 记录“我”的 17 张牌（用于发牌逐张展示）
            this->m_myDealCards.clear();
            for (int id : hand)
            {
                this->m_myDealCards.push_back(this->cardFromServerId(id));  // 转本地 Card
            }
            this->m_myDealIndex = 0;  // 当前发到第几张

            // 3) 记录底牌
            this->m_bottomCards.clear();
            for (int id : bottom)
            {
                this->m_bottomCards.push_back(this->cardFromServerId(id));  // 转 Card
            }

            // 4) 预先把底牌面板绑定卡牌（先背面显示，后续再翻面）
            this->prepareBottomCardPanels();  // 绑定 front 图

            // 5) 初始化对手手牌数 = 0（发牌过程中逐渐 +1）
            this->setOpponentHandCount(this->leftSeat(), 0);  // 左=0
            this->setOpponentHandCount(this->rightSeat(), 0);  // 右=0

            // 6) 发牌动画启动
            this->m_dealStep = 0;  // 已发出的牌数
            this->m_inDealAnim = true;  // 标记：发牌动画中


            this->m_baseCardPanel->show();  // 中心牌堆

            // 发牌背景音
            this->m_bgm->dispatchMusic();  // 发牌音乐

            // 开始逐张发牌动画
            this->startDealCardAnimation();  // 动画

            this->statusBar()->showMessage("开始发牌...");
        });

    // call_turn：轮到某 seat 叫分/抢分

    connect(this->m_client, &DdzClient::sigCallTurn, this, [=](int roomId, int seat)
        {
            Q_UNUSED(roomId);

            // 若仍在发牌动画中：先缓存，等动画结束再处理
            if (this->m_inDealAnim || this->m_inLordAnim)
            {
                this->m_pendingTurnAfterAnim = true;  // 标记
                this->m_pendingTurnSeat = seat;  // 暂存 seat
                this->m_pendingTurnIsPlay = false;  // 这是叫分回合
                return;  // return：从当前函数返回（可携带返回值）
            }

            this->setState(GameState::Bidding);  // 进入叫分阶段

            this->m_currentTurnSeat = seat;  // 当前回合 seat


            // ✅ 若轮到的 seat 当前离线：进入全局等待（不弹叫分按钮）
            if (!this->isSeatOnline(seat))
            {
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
                this->enterWait(WaitMode::OfflineTurnWaiting, seat,
                    "玩家断线", "轮到离线玩家叫分，等待其重连…");
                return;  // return：从当前函数返回（可携带返回值）
            }

            // 若之前因为该 seat 离线在等待，现在他已在线：解除等待
            if (this->m_waitMode == WaitMode::OfflineTurnWaiting && this->m_waitSeat == seat)
            {
                this->leaveWait(WaitMode::OfflineTurnWaiting);
            }

            // 我回合：显示叫分按钮
            if (seat == this->m_selfSeat)
            {
                const bool firstCall = (this->m_bidActionCount == 0);  // 是否第一轮叫分
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::CallAndGrabPage);  // 叫分页
                this->ui.buttonGroup->setCurrentBet(this->m_bestBid, firstCall);  // 根据最高分隐藏按钮
            }
            else
            {
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);  // 对手回合不显示按钮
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
            this->m_bestBid = bestScore;  // 更新最高分

            // ✅ “第一轮”叫分只发生在第一个出价的人
            const bool firstCall = (this->m_bidActionCount == 0);  // 仅第一次为 true
            this->m_bidActionCount++;  // 计数++

            // UI：显示该玩家叫分/抢分提示 + 动画 + 语音
            Player* p = this->playerFromSeat(seat);  // seat->Player
            if (p)
            {
                this->onPlayerGrabLordBet(p, score, firstCall);  // 复用 UI/语音
            }

            // biddingDone：叫分结束，确定地主
            if (biddingDone)
            {
                this->m_landlordSeat = landlordSeat;  // 保存地主 seat

                // 更新三家手牌数量（服务端此时会给出 20/17/17）
                // if (handCounts.size() == 3)
                // {
                // 左右对手用背面牌堆数量显示
                // this->setOpponentHandCount(this->leftSeat(),  handCounts[this->leftSeat()]);
                // this->setOpponentHandCount(this->rightSeat(), handCounts[this->rightSeat()]);
                // }

                // 播放“叫分结束/地主确定”动画：地主牌飞向地主手牌
                this->m_inLordAnim = true;  // 标记：地主牌动画中

                // [函数说明]
                // - 签名：QTimer::singleShot(1000, this, [=]()
              // - 作用：执行 singleShot 的核心逻辑（关键步骤见函数体注释）
                QTimer::singleShot(1000, this, [=]()
                    {
                        this->startLordToHandAnimation();  // 动画
                    });

            }

            // 更新下一回合 seat（仅用于提示，真实回合由 turn/call_turn 再决定）
            this->m_currentTurnSeat = nextSeat;  // 记录
        });

    // hand_update：推送“我”的手牌更新

    connect(this->m_client, &DdzClient::sigHandUpdate, this, [=](int roomId, int seat, const QList<int>& newHand)
        {
            Q_UNUSED(roomId);
            // 只有我的手牌会推送给我（服务器策略），但这里仍做 seat 判断
            if (seat != this->m_selfSeat)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }

            // 清空并重建我的手牌
            this->m_me->clearHandCards();

            for (int id : newHand)
            {
                Card c = this->cardFromServerId(id);  // 转 Card
                this->m_me->storeDealCard(c);  // 存入玩家数据

                // 将该牌面板归属为我（便于选牌判断）
                if (this->m_cardMap.contains(c))
                {
                    this->m_cardMap[c]->setOwner(this->m_me);  // 归属
                }
            }

            // 清理选中状态（防止“已出牌仍保持选中”）
            for (auto cp : this->m_selectedCardSet)
            {
                cp->setSelected(false);
            }
            this->m_selectedCardSet.clear();

            // 刷新我的手牌显示
            this->updateHandCardsPanel(this->m_me);  // 刷新
        });

    // turn：轮到某 seat 出牌

    connect(this->m_client, &DdzClient::sigTurn, this, [=](int roomId, int seat)
        {
            Q_UNUSED(roomId);
            // 若仍在动画：缓存
            if (this->m_inDealAnim || this->m_inLordAnim)
            {
                this->m_pendingTurnAfterAnim = true;  // 标记
                this->m_pendingTurnSeat = seat;  // 暂存 seat
                this->m_pendingTurnIsPlay = true;  // 这是出牌回合
                return;  // return：从当前函数返回（可携带返回值）
            }

            // 进入 Playing 阶段
            this->setState(GameState::Playing);  // 状态

            // 更新当前回合 seat
            this->m_currentTurnSeat = seat;  // 记录

            // ✅ 根据“上一手是否存在”推导 can_pass
            // - m_pendingSeat == -1：台面为空（先手），不能不出
            // - m_pendingSeat == seat：自己是上一手玩家（新一轮先手），不能不出
            // - 其余：可以不出
            this->m_turnCanPass = (this->m_pendingSeat != -1 && this->m_pendingSeat != seat);

            // 断线重连后若缺少“上一手牌”快照，则不强制限制 pass（交由服务端判定）
            if (seat == this->m_selfSeat && this->m_pendingInfoUntrusted)
            {
                this->m_turnCanPass = true;
            }

            // 为所有玩家设置 pending（用于 UI 判断先手/后手语音）
            Player* pendingPlayer = (this->m_pendingSeat >= 0) ? this->playerFromSeat(this->m_pendingSeat) : nullptr;
            for (Player* p : this->m_playerList)
            {
                p->setPending(this->m_pendingCards, pendingPlayer);  // 同步 pending
            }


            // ✅ 若轮到的 seat 当前离线：进入全局等待（本地不启动倒计时、不显示按钮）
            if (!this->isSeatOnline(seat))
            {
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
                this->enterWait(WaitMode::OfflineTurnWaiting, seat,
                    "玩家断线", "轮到离线玩家出牌，等待其重连…");
                return;  // return：从当前函数返回（可携带返回值）
            }

            // 若之前因为该 seat 离线在等待，现在他已在线：解除等待
            if (this->m_waitMode == WaitMode::OfflineTurnWaiting && this->m_waitSeat == seat)
            {
                this->leaveWait(WaitMode::OfflineTurnWaiting);
            }

            // 我回合：显示出牌按钮
            if (seat == this->m_selfSeat)
            {
                if (this->m_turnCanPass)
                {
                    this->ui.buttonGroup->setCurrentPage(ButtonGroup::PlayAndRefusePage);  // 出牌/不出
                }
                else
                {
                    this->ui.buttonGroup->setCurrentPage(ButtonGroup::OnlyPlayCardsPage);  // 只能出牌
                }

                // 启动倒计时（两种情况都启动）
                if (this->m_userTicking)
                {
                    this->m_userTicking->startTicking();  // 启动
                }
            }
            else
            {
                this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);  // 对手回合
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
                            this->m_cardMap[last[i]]->hide();
                        }
                    }
                    this->m_playerContextMap[p].lastPlayCards.clear();
                }
                this->m_pendingSeat = -1;  // 清 pending
                this->m_pendingCards.clear();  // 清 pending
            }

            // 2) 组装 Cards
            Cards playCards;  // 本次出牌
            for (int id : cards)
            {
                Card c = this->cardFromServerId(id);  // 转 Card
                playCards.add(c);  // 加入

                // 将该牌面板“归属”给该 seat（更符合逻辑）
                Player* owner = this->playerFromSeat(seat);
                if (owner && this->m_cardMap.contains(c))
                {
                    this->m_cardMap[c]->setOwner(owner);
                }
            }

            // 3) 更新 pending
            this->m_pendingSeat = seat;  // 记录上一手玩家
            this->m_pendingCards = playCards;  // 记录上一手牌

            // 一旦收到服务端 play_ok，本地 pending 信息就可信了
            this->m_pendingInfoUntrusted = false;

            // 4) 触发 UI 出牌响应（复用单机逻辑：Player::playCards 会 emit sigPlayCards）
            Player* p = this->playerFromSeat(seat);  // seat->Player
            if (p)
            {
                p->playCards(playCards);  // 触发 UI 更新
            }

            // 5) 更新手牌数量（对手用背面堆叠）
            if (handCounts.size() == 3)
            {
                this->setOpponentHandCount(this->leftSeat(), handCounts[this->leftSeat()]);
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
                            this->m_cardMap[last[i]]->hide();
                        }
                    }
                    this->m_playerContextMap[p].lastPlayCards.clear();
                }

                this->m_pendingSeat = -1;  // 台面清空
                this->m_pendingCards.clear();  // 台面清空

                // 清台后 pending 已明确为空
                this->m_pendingInfoUntrusted = false;
            }

            // 触发 UI “不出”提示（传空 Cards）
            Player* p = this->playerFromSeat(seat);
            if (p)
            {
                Cards empty;  // 空牌
                p->playCards(empty);  // emit sigPlayCards(empty)
            }

            // 更新对手手牌数量
            if (handCounts.size() == 3)
            {
                this->setOpponentHandCount(this->leftSeat(), handCounts[this->leftSeat()]);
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
            this->m_landlordSeat = landlordSeat;  // 保存

            // 更新累计分数（scoreDelta 是每局增量）
            if (scoreDelta.size() == 3)
            {
                for (int seat = 0; seat < 3; ++seat)
                {
                    Player* p = this->playerFromSeat(seat);  // seat->Player
                    if (!p)
                    {
                        continue;  // continue：结束本轮循环并进入下一轮
                    }
                    p->setScore(p->getScore() + scoreDelta[seat]);  // 累加
                }
            }

            // 刷新分数面板
            this->updatePlayerScores();  // 更新 UI

            // 停止倒计时
            if (this->m_userTicking)
            {
                this->m_userTicking->stopTicking();  // 停止
            }

            // 结束音乐
            this->m_lastWinnerSeat = winnerSeat;  // 保存赢家 seat

            const bool isWin = (winnerSeat == this->m_selfSeat);  // 我是否胜利
            if (this->m_bgm)
            {
                this->m_bgm->stopBGM();  // 停止背景
                this->m_bgm->endMusic(isWin);  // 结算音效
            }

            // 显示结算面板（继续游戏=再次匹配）
            this->showEndingPanel();  // 弹面板

            this->statusBar()->showMessage("游戏结束");
        });

    // 3) 发起 WebSocket 连接
    QUrl wsUrl;
    wsUrl.setScheme("ws");  // ws:
    wsUrl.setHost(this->m_host);  // host
    wsUrl.setPort(this->m_port);  // port
    wsUrl.setPath("/ws");  // /ws

    QUrlQuery q;  // query
    q.addQueryItem("token", this->m_token);  // token
    wsUrl.setQuery(q);  // 写入 query

    this->m_wsUrl = wsUrl;  // ✅ 保存：自动重连复用
    this->m_client->connectToServer(this->m_wsUrl);  // 连接
}

// ============================= 状态切换 =============================

// [函数说明]
// - 签名：void GamePannel::setState(GameState s)
// - 作用：设置 State 并同步更新相关状态/界面
void GamePannel::setState(GameState s)
{
    this->m_state = s;  // 保存状态

    switch (s)
    {
    case GameState::Lobby:  // 大厅
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::StartGamePage);
        this->ui.buttonGroup->setMatchMode(false);  // “开始匹配”
        break;  // break：跳出当前 switch/循环
    case GameState::Matching:  // 匹配中
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::StartGamePage);  // 仍是开始页
        this->ui.buttonGroup->setMatchMode(true);  // “取消匹配”
        break;  // break：跳出当前 switch/循环
    case GameState::WaitingReady:  // 等待准备
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::ReadyPage);  // 准备页
        break;  // break：跳出当前 switch/循环
    case GameState::Dealing:  // 发牌
    case GameState::Bidding:  // 叫分
    case GameState::Playing:  // 出牌
    case GameState::Finished:  // 结算
    default:  // switch 默认分支：未匹配任何 case 时执行
        // 其他状态的按钮显示由具体消息驱动（turn/call_turn）
        break;  // break：跳出当前 switch/循环
    }
}

// ============================= seat <-> Player =============================

// [函数说明]
// - 签名：Player* GamePannel::playerFromSeat(int seat) const
// - 作用：执行 playerFromSeat 的核心逻辑（关键步骤见函数体注释）
Player* GamePannel::playerFromSeat(int seat) const
{
    return this->m_seatToPlayer.value(seat, nullptr);  // QHash 查找
}


// [函数说明]
// - 签名：int GamePannel::seatFromPlayer(Player* p) const
// - 作用：执行 seatFromPlayer 的核心逻辑（关键步骤见函数体注释）
int GamePannel::seatFromPlayer(Player* p) const
{
    for (auto it = this->m_seatToPlayer.begin(); it != this->m_seatToPlayer.end(); ++it)
    {
        if (it.value() == p)
        {
            return it.key();  // 找到
        }
    }
    return -1;  // 未找到
}


// [函数说明]
// - 签名：int GamePannel::uiIndexFromSeat(int seat) const
// - 作用：执行 uiIndexFromSeat 的核心逻辑（关键步骤见函数体注释）
int GamePannel::uiIndexFromSeat(int seat) const
{
    // UI 固定：左=0 我=1 右=2
    if (seat == this->leftSeat())
    {
        return 0;  // return：从当前函数返回（可携带返回值）
    }
    if (seat == this->m_selfSeat)
    {
        return 1;  // return：从当前函数返回（可携带返回值）
    }
    if (seat == this->rightSeat())
    {
        return 2;  // return：从当前函数返回（可携带返回值）
    }
    return -1;  // return：从当前函数返回（可携带返回值）
}


// [函数说明]
// - 签名：int GamePannel::leftSeat() const
// - 作用：执行 leftSeat 的核心逻辑（关键步骤见函数体注释）
int GamePannel::leftSeat() const
{
    // 左对手 = (self - 1 + 3) % 3
    return (this->m_selfSeat + 2) % 3;  // 取模
}


// [函数说明]
// - 签名：int GamePannel::rightSeat() const
// - 作用：执行 rightSeat 的核心逻辑（关键步骤见函数体注释）
int GamePannel::rightSeat() const
{
    // 右对手 = (self + 1) % 3
    return (this->m_selfSeat + 1) % 3;  // 取模
}

// ============================= card_id <-> Card =============================

// [函数说明]
// - 签名：Card GamePannel::cardFromServerId(int id) const
// - 作用：执行 cardFromServerId 的核心逻辑（关键步骤见函数体注释）
Card GamePannel::cardFromServerId(int id) const
{
    // 52/53：大小王
    if (id == 52)
    {
        return Card(Card::Suit_end, Card::Card_Joker);  // return：从当前函数返回（可携带返回值）
    }
    if (id == 53)
    {
        return Card(Card::Suit_end, Card::Card_BigJoker);  // return：从当前函数返回（可携带返回值）
    }

    // 0..51：suit(0..3) + rank(0..12)
    const int suit = id / 13;  // 0..3
    const int rank = id % 13;  // 0..12(3..2)

    // suit 映射（服务端：0=Spades 1=Hearts 2=Diamonds 3=Clubs）
    Card::CardSuit cs = Card::Suit_end;  // 默认
    switch (suit)
    {
    case 0: cs = Card::Spades;   break;  // 黑桃
    case 1: cs = Card::Hearts;   break;  // 红桃
    case 2: cs = Card::Diamonds; break;  // 方块
    case 3: cs = Card::Clubs;    break;  // 梅花
    default: cs = Card::Suit_end; break;  // switch 默认分支：未匹配任何 case 时执行
    }

    // rank 映射：0->3 ... 12->2
    Card::CardPoint cp = static_cast<Card::CardPoint>(rank + 1);  // enum: Card_3=1

    return Card(cs, cp);  // 构造
}


// [函数说明]
// - 签名：int GamePannel::serverIdFromCard(const Card& c) const
// - 作用：执行 serverIdFromCard 的核心逻辑（关键步骤见函数体注释）
int GamePannel::serverIdFromCard(const Card& c) const
{
    // 大小王
    if (c.getPoint() == Card::Card_Joker)
    {
        return 52;  // return：从当前函数返回（可携带返回值）
    }
    if (c.getPoint() == Card::Card_BigJoker)
    {
        return 53;  // return：从当前函数返回（可携带返回值）
    }

    // rank
    const int rank = static_cast<int>(c.getPoint()) - 1;  // Card_3=1 -> 0

    // suit 反向映射
    int suit = 0;  // 0..3
    switch (c.getSuit())
    {
    case Card::Spades:   suit = 0; break;  // 黑桃
    case Card::Hearts:   suit = 1; break;  // 红桃
    case Card::Diamonds: suit = 2; break;  // 方块
    case Card::Clubs:    suit = 3; break;  // 梅花
    default: suit = 0; break;  // switch 默认分支：未匹配任何 case 时执行
    }

    return suit * 13 + rank;  // 合成 id
}

// ============================= 清理整局 UI（开局/重开用） =============================

// [函数说明]
// - 签名：void GamePannel::resetRoundUi()
// - 作用：执行 resetRoundUi 的核心逻辑（关键步骤见函数体注释）
void GamePannel::resetRoundUi()
{
    // 1) 清理所有卡牌面板（54 张）
    for (auto it = this->m_cardMap.begin(); it != this->m_cardMap.end(); ++it)
    {
        CardPanel* cp = it.value();  // 面板
        cp->setSelected(false);  // 取消选中
        cp->setFrontSide(true);  // 默认正面（之后按玩家再调整）
        cp->hide();
        cp->setOwner(nullptr);  // 清归属
    }

    // 2) 清理底牌面板
    for (auto* cp : this->m_lordCardPanelList)
    {
        cp->setFrontSide(false);  // 背面
        cp->hide();
    }

    // 3) 清理台面出牌
    for (Player* p : this->m_playerList)
    {

        this->m_playerContextMap[p].infoLabel->hide();
        this->m_playerContextMap[p].infoLabel->setText("");  // 清文字


        this->m_playerContextMap[p].roleImage->hide();

        // 清台面记录
        this->m_playerContextMap[p].lastPlayCards.clear();

        // 清手牌数据
        p->clearHandCards();
    }

    // 4) 清理对手背面牌堆
    for (auto* cp : this->m_leftBackPanels)
    {
        cp->deleteLater();  // 延迟销毁
    }
    for (auto* cp : this->m_rightBackPanels)
    {
        cp->deleteLater();  // 延迟销毁
    }
    this->m_leftBackPanels.clear();
    this->m_rightBackPanels.clear();

    // 5) 清理选中集合
    this->m_selectedCardSet.clear();

    // 6) 清理 pending
    this->m_pendingSeat = -1;  // 无上一手
    this->m_pendingCards.clear();  // 空

    // 7) 叫分状态重置
    this->m_bestBid = 0;  // 最高分=0
    this->m_bidActionCount = 0;  // 叫分动作计数

    // 8) 回合标记
    this->m_currentTurnSeat = -1;  // 未开始
    this->m_turnCanPass = false;  // 默认不能不出

    // 9) base card
    this->m_baseCardPanel->show();
}


// ============================= 动画结束后处理缓存的回合消息 =============================

// [函数说明]
// - 签名：void GamePannel::applyPendingTurnAfterAnim()
// - 作用：执行 applyPendingTurnAfterAnim 的核心逻辑（关键步骤见函数体注释）
void GamePannel::applyPendingTurnAfterAnim()
{
    if (!this->m_pendingTurnAfterAnim)  // 没有缓存
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 清除标记（避免递归/重复）
    const int seat = this->m_pendingTurnSeat;  // 取 seat
    const bool isPlay = this->m_pendingTurnIsPlay;  // 取类型
    this->m_pendingTurnAfterAnim = false;  // 清标记

    if (!isPlay)
    {
        // ======================== 叫分回合 ========================
        this->setState(GameState::Bidding);  // 切到叫分
        this->m_currentTurnSeat = seat;  // 当前 seat

        // ✅ 若轮到的 seat 当前离线：进入全局等待（不弹叫分按钮）
        if (!this->isSeatOnline(seat))
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
            this->enterWait(WaitMode::OfflineTurnWaiting, seat,
                "玩家断线", "轮到离线玩家叫分，等待其重连…");
            return;  // return：从当前函数返回（可携带返回值）
        }

        if (this->m_waitMode == WaitMode::OfflineTurnWaiting && this->m_waitSeat == seat)
        {
            this->leaveWait(WaitMode::OfflineTurnWaiting);
        }

        if (seat == this->m_selfSeat)  // 我回合
        {
            const bool firstCall = (this->m_bidActionCount == 0);  // 第一轮？
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::CallAndGrabPage);
            this->ui.buttonGroup->setCurrentBet(this->m_bestBid, firstCall);
        }
        else
        {
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
        }
        return;  // return：从当前函数返回（可携带返回值）
    }

    // ======================== 出牌回合 ========================
    this->setState(GameState::Playing);  // 出牌阶段
    this->m_currentTurnSeat = seat;  // 当前 seat

    this->m_turnCanPass = (this->m_pendingSeat != -1 && this->m_pendingSeat != seat);  // 推导是否可不出

    // 断线重连后若缺少“上一手牌”快照，则不强制限制 pass（交由服务端判定）
    if (seat == this->m_selfSeat && this->m_pendingInfoUntrusted)
    {
        this->m_turnCanPass = true;
    }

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


// ============================= 断线重连/全局等待：工具函数 =============================


// [函数说明]
// - 签名：bool GamePannel::isSeatOnline(int seat) const
// - 作用：执行 isSeatOnline 的核心逻辑（关键步骤见函数体注释）
bool GamePannel::isSeatOnline(int seat) const
{
    if (seat < 0 || seat >= 3)
    {
        return true;  // return：从当前函数返回（可携带返回值）
    }
    return this->m_seatOnline[seat];  // return：从当前函数返回（可携带返回值）
}


void GamePannel::setSeatOnline(int seat, bool online)
{
    if (seat < 0 || seat >= 3)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }
    this->m_seatOnline[seat] = online;
}


void GamePannel::enterWait(WaitMode mode, int seat, const QString& title, const QString& detail)
{
    this->m_waitMode = mode;
    this->m_waitSeat = seat;
    this->m_globalWaiting = true;

    // 停止倒计时（不管是不是我回合，统一收敛）
    if (this->m_userTicking)
    {
        this->m_userTicking->stopTicking();
    }

    // 隐藏底部按钮（避免误操作）
    this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);

    // 显示遮罩
    if (this->m_waitOverlay)
    {
        this->m_waitOverlay->setText(title + "\n" + detail);
        this->m_waitOverlay->show();
        this->m_waitOverlay->raise();
    }
}


// [函数说明]
// - 签名：void GamePannel::leaveWait(WaitMode mode)
// - 作用：执行 leaveWait 的核心逻辑（关键步骤见函数体注释）
void GamePannel::leaveWait(WaitMode mode)
{
    if (this->m_waitMode != mode)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    this->m_waitMode = WaitMode::None;
    this->m_waitSeat = -1;
    this->m_globalWaiting = false;

    if (this->m_waitOverlay)
    {
        this->m_waitOverlay->hide();
    }
}


void GamePannel::startAutoReconnect()
{
    if (!this->m_reconnectTimer)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    this->m_reconnectAttempt = 0;
    if (!this->m_reconnectTimer->isActive())
    {
        this->m_reconnectTimer->setInterval(1000);
        this->m_reconnectTimer->start();
    }
}


void GamePannel::stopAutoReconnect()
{
    if (this->m_reconnectTimer && this->m_reconnectTimer->isActive())
    {
        this->m_reconnectTimer->stop();
    }
    this->m_reconnectAttempt = 0;
}


// [函数说明]
// - 签名：void GamePannel::onReconnectTick()
// - 作用：事件处理：响应 onReconnectTick（用户操作/网络消息/计时器回调）
void GamePannel::onReconnectTick()
{
    if (!this->m_client)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 已连接就不重复 open（真正是否恢复要看 reconnect_state）
    if (this->m_client->isConnected())
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 简单退避：1s, 2s, 3s, 5s, 8s...
    ++this->m_reconnectAttempt;

    int nextMs = 1000;
    if (this->m_reconnectAttempt <= 3)
    {
        nextMs = 1000 * this->m_reconnectAttempt;
    }
    else if (this->m_reconnectAttempt <= 6)
    {
        nextMs = 5000;
    }
    else
    {
        nextMs = 8000;
    }

    this->m_reconnectTimer->setInterval(nextMs);

    // 发起重连
    this->m_client->connectToServer(this->m_wsUrl);
}


// [函数说明]
// - 签名：static QList<int> toIntListFromJson(const QJsonValue& v)
// - 作用：执行 toIntListFromJson 的核心逻辑（关键步骤见函数体注释）
static QList<int> toIntListFromJson(const QJsonValue& v)
{
    QList<int> out;
    if (!v.isArray())
    {
        return out;  // return：从当前函数返回（可携带返回值）
    }
    for (const auto& x : v.toArray())
    {
        out.push_back(x.toInt());
    }
    return out;  // return：从当前函数返回（可携带返回值）
}


void GamePannel::renderLastPlayStatic(int seat, const QList<int>& cardIds)
{
    if (seat < 0 || seat >= 3 || cardIds.isEmpty())
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    Player* player = this->playerFromSeat(seat);
    if (!player)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    Cards playCards;
    for (int id : cardIds)
    {
        const Card c = this->cardFromServerId(id);
        playCards.add(c);

        // 设置归属（避免将来需要隐藏/清台时找不到）
        if (this->m_cardMap.contains(c))
        {
            this->m_cardMap[c]->setOwner(player);
        }
    }

    // 记录 lastPlayCards（用于之后 trick_reset 清台时隐藏）
    this->m_playerContextMap[player].lastPlayCards = playCards;

    // 静态摆放到出牌区（不触发音效/动画）
    QRect playAreaRect = this->m_playerContextMap[player].playAreaRect;
    QVector<Card> vcards = playCards.toOrderlyList(Cards::SortType::Display);

    int space = 24;
    for (int i = 0; i < vcards.size(); ++i)
    {
        CardPanel* cp = this->m_cardMap[vcards[i]];
        cp->setFrontSide(true);

        if (this->m_playerContextMap[player].cardAlign == PlayerContext::CardAlign::Horizontal)
        {
            int x = playAreaRect.left() + (playAreaRect.width() - (vcards.size() - 1) * space - this->cardSize.width()) / 2;
            int y = playAreaRect.top() + (playAreaRect.height() - this->cardSize.height()) / 2;
            cp->move(x + i * space, y);
        }
        else
        {
            int x = playAreaRect.left() + (playAreaRect.width() - this->cardSize.width()) / 2;
            int y = playAreaRect.top() + (playAreaRect.height() - (vcards.size() - 1) * space - this->cardSize.height()) / 2;
            cp->move(x, y + i * space);
        }

        cp->show();
        cp->raise();
    }
}


// [函数说明]
// - 签名：void GamePannel::restoreFromReconnectState(const QJsonObject& st)
// - 作用：执行 restoreFromReconnectState 的核心逻辑（关键步骤见函数体注释）
void GamePannel::restoreFromReconnectState(const QJsonObject& st)
{
    // reconnect_state 字段（来自服务端 ws_session.cpp）：
    // - room_id/seat/phase/players/ready/landlord_seat/hand/bottom/hand_counts
    // - 断线恢复增强字段（本次补充）：best_bid_score/bid_count/turn_seat/last_play_seat/last_play_cards/online

    const int roomId = st.value("room_id").toInt();
    const int selfSeat = st.value("seat").toInt();
    const QString phase = st.value("phase").toString();

    this->m_roomId = roomId;
    this->m_selfSeat = selfSeat;

    // 动画标志全部清空（断线恢复走“静态恢复”，不再走发牌/地主动画）
    this->m_inDealAnim = false;
    this->m_inLordAnim = false;
    this->m_pendingTurnAfterAnim = false;

    // 重新建立 seat->Player 映射（reconnect 不会走 match_found）
    this->m_seatToPlayer.clear();
    this->m_seatToPlayer[this->m_selfSeat] = this->m_me;
    this->m_seatToPlayer[this->leftSeat()] = this->m_playerList[0];
    this->m_seatToPlayer[this->rightSeat()] = this->m_playerList[2];

    // 清 UI（清台面/清背面牌堆/清提示/清选中等）
    this->resetRoundUi();

    // reconnect_state 恢复是“静态恢复”，非 waiting_ready 阶段不应显示中心牌堆
    if (phase != "waiting_ready" && this->m_baseCardPanel)
    {
        this->m_baseCardPanel->hide();
    }

    // players：seat->uid
    this->m_seatToUserId.clear();
    this->m_roomPlayers.clear();
    if (st.value("players").isArray())
    {
        const auto arr = st.value("players").toArray();
        for (int i = 0; i < arr.size() && i < 3; ++i)
        {
            const qint64 uid = static_cast<qint64>(arr[i].toDouble());
            this->m_seatToUserId[i] = uid;
            this->m_roomPlayers.push_back(uid);
        }
    }

    // online：seat 在线状态（若服务端未提供，默认都在线）
    if (st.value("online").isArray())
    {
        const auto arr = st.value("online").toArray();
        for (int i = 0; i < arr.size() && i < 3; ++i)
        {
            this->m_seatOnline[i] = arr[i].toBool();
        }
    }
    else
    {
        this->m_seatOnline = { true, true, true };
    }

    // ready：显示 ready.png（仅在 waiting_ready/dealt 阶段有意义）
    if (phase == "waiting_ready" || phase == "dealt")
    {
        if (st.value("ready").isArray())
        {
            const auto arr = st.value("ready").toArray();
            for (int i = 0; i < arr.size() && i < 3; ++i)
            {
                if (!arr[i].toBool())
                {
                    continue;  // continue：结束本轮循环并进入下一轮
                }

                Player* p = this->playerFromSeat(i);
                if (!p)
                {
                    continue;  // continue：结束本轮循环并进入下一轮
                }

                QLabel* info = this->m_playerContextMap[p].infoLabel;
                if (!info)
                {
                    continue;  // continue：结束本轮循环并进入下一轮
                }

                info->setAlignment(Qt::AlignCenter);
                info->setText(QString());
                info->setStyleSheet(QString());
                info->setFixedSize(160, 98);

                const QRect r = this->m_playerContextMap[p].playAreaRect;
                info->move(r.left() + (r.width() - info->width()) / 2,
                    r.top() + (r.height() - info->height()) / 2);

                const QPixmap pix(":/Animation/images/ready.png");
                info->setPixmap(pix.scaled(info->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                info->show();
            }
        }
    }

    // 设置昵称/性别（沿用 room_ready）
    for (auto it = this->m_seatToPlayer.begin(); it != this->m_seatToPlayer.end(); ++it)
    {
        const int seat = it.key();
        Player* p = it.value();

        const qint64 uid = this->m_seatToUserId.value(seat, -1);
        if (p == this->m_me)
        {
            p->setName(this->m_username.isEmpty() ? QString("玩家%1").arg(uid) : this->m_username);
        }
        else
        {
            p->setName(QString("玩家%1").arg(uid));
        }
        p->setGender((uid % 2 == 0) ? Player::Gender::Male : Player::Gender::Female);
    }

    // 叫分阶段恢复所需字段
    this->m_bestBid = st.value("best_bid_score").toInt(0);
    this->m_bidActionCount = st.value("bid_count").toInt(0);

    // landlord/hand/bottom/hand_counts
    this->m_landlordSeat = st.value("landlord_seat").toInt(-1);

    // 手牌（只给自己）
    const QList<int> handIds = toIntListFromJson(st.value("hand"));
    this->m_me->clearHandCards();
    for (int id : handIds)
    {
        const Card c = this->cardFromServerId(id);
        this->m_me->storeDealCard(c);

        if (this->m_cardMap.contains(c))
        {
            this->m_cardMap[c]->setOwner(this->m_me);
        }
    }
    this->updateHandCardsPanel(this->m_me);

    // 底牌
    this->m_bottomCards.clear();
    const QList<int> bottomIds = toIntListFromJson(st.value("bottom"));
    for (int id : bottomIds)
    {
        this->m_bottomCards.push_back(this->cardFromServerId(id));
    }
    this->prepareBottomCardPanels();

    // Dealt/Bidding 阶段：底牌三张应显示在顶部（背面），等待确定地主后再翻面
    if ((phase == "dealt" || phase == "bidding") && this->m_landlordSeat < 0)
    {
        for (int i = 0; i < this->m_lordCardPanelList.size(); ++i)
        {
            if (!this->m_lordCardPanelList[i])
            {
                continue;
            }
            this->m_lordCardPanelList[i]->setFrontSide(false);
            this->m_lordCardPanelList[i]->show();
            this->m_lordCardPanelList[i]->raise();
        }
    }

    // 手牌数量
    const QList<int> counts = toIntListFromJson(st.value("hand_counts"));
    if (counts.size() == 3)
    {
        this->setOpponentHandCount(this->leftSeat(), counts[this->leftSeat()]);
        this->setOpponentHandCount(this->rightSeat(), counts[this->rightSeat()]);
    }

    // 如果已确定地主：显示地主/农民头像 + 展示底牌三张
    if (this->m_landlordSeat >= 0 && this->m_landlordSeat < 3)
    {
        this->showPlayerRoleImage();

        for (int i = 0; i < this->m_lordCardPanelList.size(); ++i)
        {
            CardPanel* top = this->m_lordCardPanelList[i];
            if (!top) continue;

            if (i < this->m_bottomCards.size() && this->m_cardMap.contains(this->m_bottomCards[i]))
            {
                top->setImages(this->m_cardMap[this->m_bottomCards[i]]->getFrontImage(), this->m_cardBackImage);
                top->setFrontSide(true);
            }
            top->show();
            top->raise();
        }
    }

    // 出牌阶段恢复：last_play + 当前 turn（若服务端已提供）
    this->m_pendingSeat = st.value("last_play_seat").toInt(-1);
    this->m_pendingCards.clear();

    const QList<int> lastIds = toIntListFromJson(st.value("last_play_cards"));
    if (this->m_pendingSeat >= 0 && !lastIds.isEmpty())
    {
        for (int id : lastIds)
        {
            this->m_pendingCards.add(this->cardFromServerId(id));
        }
        this->renderLastPlayStatic(this->m_pendingSeat, lastIds);
    }

    // 同步 pending（用于本地出牌预检/语音先手后手判断）
    Player* pendingPlayer = (this->m_pendingSeat >= 0) ? this->playerFromSeat(this->m_pendingSeat) : nullptr;
    for (Player* p : this->m_playerList)
    {
        p->setPending(this->m_pendingCards, pendingPlayer);
    }

    // 若服务端未提供 last_play 快照：标记为不可信，后续 turn 时不阻止 pass/play（交由服务端校验）
    if (phase == "playing")
    {
        this->m_pendingInfoUntrusted = !(this->m_pendingSeat >= 0 && !lastIds.isEmpty());
    }
    else
    {
        this->m_pendingInfoUntrusted = false;
    }

    // phase 切换（按钮由后续 call_turn/turn 决定）
    if (phase == "waiting_ready")
    {
        this->setState(GameState::WaitingReady);
    }
    else if (phase == "dealt")
    {
        // 已发牌完成（静态恢复），等待 call_turn 决定叫分按钮
        this->setState(GameState::Bidding);
        this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
    }
    else if (phase == "bidding")
    {
        this->setState(GameState::Bidding);
    }
    else if (phase == "playing")
    {
        this->setState(GameState::Playing);
    }
    else
    {
        // finished/unknown：回大厅（房间可能已回收）
        this->setState(GameState::Lobby);
    }

    // 若服务端提供了当前回合 seat（可用于“轮到离线玩家时立即等待”）
    int curSeat = -1;
    if (phase == "bidding")
    {
        curSeat = st.value("bid_turn_seat").toInt(-1);
    }
    else
    {
        curSeat = st.value("turn_seat").toInt(-1);
    }
    if (curSeat >= 0)
    {
        this->m_currentTurnSeat = curSeat;
        if (!this->isSeatOnline(curSeat))
        {
            this->enterWait(WaitMode::OfflineTurnWaiting, curSeat,
                "玩家断线", "轮到离线玩家操作，等待其重连…");
        }
    }
}

