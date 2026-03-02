#include "GamePannel.h"
#include "PlayHand.h"


#include <QMessageBox>

// ============================= 分数面板 =============================

// [函数说明]
// - 签名：void GamePannel::updatePlayerScores()
// - 作用：执行 updatePlayerScores 的核心逻辑（关键步骤见函数体注释）
void GamePannel::updatePlayerScores()
{
    // ScorePanel 的 UI 顺序固定：左 / 我 / 右
    this->ui.scorePanel->setScores(
        this->m_playerList[0]->getScore(),  // 左玩家分数
        this->m_playerList[1]->getScore(),  // 我分数
        this->m_playerList[2]->getScore());  // 右玩家分数
}

// ============================= 发牌：把“已知牌”交给玩家 =============================

void GamePannel::disposHandCards(Player* player, const Cards& hcards)
{
    // 将这些牌对应的 CardPanel 归属设置为该玩家（便于后续移动/选牌判断）
    QVector<Card> hcList = hcards.toOrderlyList();  // 转为可遍历顺序
    for (int i = 0; i < hcList.size(); ++i)  // 遍历所有牌
    {
        CardPanel* cp = this->m_cardMap[hcList[i]];  // 找到该牌的唯一面板
        cp->setOwner(player);  // 归属到 player
    }

    // 调用通用刷新函数
    this->updateHandCardsPanel(player);  // 刷新手牌布局
}

// ============================= 手牌布局刷新 =============================

// [函数说明]
// - 签名：void GamePannel::updateHandCardsPanel(Player* player)
// - 作用：执行 updateHandCardsPanel 的核心逻辑（关键步骤见函数体注释）
void GamePannel::updateHandCardsPanel(Player* player)
{
    // 联机版：
    // - “我”显示真实手牌
    // - “对手”只显示背面牌堆（数量由服务端 hand_counts 决定）

    const int space = 20;  // 堆叠间隔
    QRect cardAreaRect = this->m_playerContextMap[player].cardAreaRect;  // 手牌显示区域

    // -------------------- 我：显示真实手牌 --------------------
    if (player == this->m_me)
    {
        Cards hcs = player->getHandCards();  // 取玩家手牌
        QVector<Card> hcList = hcs.toOrderlyList();  // 默认排序（点数从小到大）

        for (int i = 0; i < hcList.size(); ++i)  // 遍历每张牌
        {
            CardPanel* cp = this->m_cardMap[hcList[i]];
            cp->setFrontSide(true);  // 我手牌显示正面

            // 横向摆放：计算起始 x/y
            int x0 = cardAreaRect.left() + (cardAreaRect.width() - (hcList.size() - 1) * space - this->cardSize.width()) / 2;  // 起点 x
            int y0 = cardAreaRect.top() + (cardAreaRect.height() - this->cardSize.height()) / 2;  // 起点 y

            // 被选中则“跳牌”
            if (cp->isSelected())
            {
                y0 -= 10;  // 上移 10px
            }

            cp->move(x0 + i * space, y0);  // 移动到目标位置
            cp->show();
            cp->raise();  // 置顶
        }
        return;
    }

    // -------------------- 对手：显示背面牌堆 --------------------
    int seat = this->seatFromPlayer(player);  // 通过映射拿到 seat

    QVector<CardPanel*>* backList = nullptr;  // 指向对应背面列表
    if (seat == this->leftSeat())  // 左对手
    {
        backList = &this->m_leftBackPanels;  // 绑定左列表
    }
    else if (seat == this->rightSeat())  // 右对手
    {
        backList = &this->m_rightBackPanels;  // 绑定右列表
    }
    else
    {
        return;  // seat 不明确则不处理
    }

    // 纵向摆放：居中堆叠
    int count = backList->size();  // 背面牌数量
    for (int i = 0; i < count; ++i)  // 遍历每张背面牌
    {
        CardPanel* cp = (*backList)[i];  // 取面板
        cp->setFrontSide(false);

        int x = cardAreaRect.left() + (cardAreaRect.width() - this->cardSize.width()) / 2;  // x 居中
        int y0 = cardAreaRect.top() + (cardAreaRect.height() - (count - 1) * space - this->cardSize.height()) / 2;  // y 起点

        cp->move(x, y0 + i * space);  // 纵向堆叠
        cp->show();
        cp->raise();  // 置顶
    }
}

// ============================= 设置对手手牌数 =============================

void GamePannel::setOpponentHandCount(int seat, int count)
{
    // 只关心左右对手
    QVector<CardPanel*>* backList = nullptr;  // 目标背面列表
    Player* owner = nullptr;  // 该背面牌归属（用于逻辑一致性）

    if (seat == this->leftSeat())
    {
        backList = &this->m_leftBackPanels;  // 左
        owner = this->m_playerList[0];  // UI 左玩家
    }
    else if (seat == this->rightSeat())
    {
        backList = &this->m_rightBackPanels;  // 右
        owner = this->m_playerList[2];  // UI 右玩家
    }
    else
    {
        return;  // 非左右对手不处理
    }

    // 现有数量
    int cur = backList->size();  // 当前牌堆数量

    // 需要增加
    while (cur < count)
    {
        CardPanel* p = new CardPanel(this);  // 新建一张背面牌
        p->setImages(this->m_cardBackImage, this->m_cardBackImage);  // 正反都用背面图（保险）
        p->setFrontSide(false);  // 默认背面
        p->setOwner(owner);  // 归属给对手
        p->hide();
        backList->push_back(p);  // 加入列表
        ++cur;  // 更新计数
    }

    // 需要减少
    while (cur > count)
    {
        CardPanel* p = backList->back();  // 取最后一张
        backList->pop_back();  // 移出列表
        p->deleteLater();  // 延迟销毁（安全）
        --cur;  // 更新计数
    }

    // 刷新该玩家的手牌区域（对手会走“背面堆叠”逻辑）
    Player* pl = this->playerFromSeat(seat);  // seat -> Player
    if (pl)
    {
        this->updateHandCardsPanel(pl);  // 刷新布局
    }
}

// ============================= 叫分/抢地主提示 =============================

void GamePannel::onPlayerGrabLordBet(Player* player, int bet, bool first)
{
    // 统一修正提示框的尺寸/位置（ready_ok 阶段可能调用过 adjustSize 导致尺寸过小，从而出现“只显示左上角一小块”）
    auto& ctx = this->m_playerContextMap[player];
    QLabel* info = ctx.infoLabel;
    if (!info)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }
    info->setStyleSheet(QString());
    info->setText(QString());
    info->setFixedSize(160, 98);
    info->setAlignment(Qt::AlignCenter);
    const QRect r = ctx.playAreaRect;
    info->move(r.left() + (r.width() - info->width()) / 2,
        r.top() + (r.height() - info->height()) / 2);

    // bet==0：不抢
    if (bet == 0)
    {
        const QPixmap pix(":/Animation/images/buqinag.png");
        info->setPixmap(pix.scaled(info->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));  // 不抢
    }
    else
    {
        // first=true：叫地主；否则：抢地主
        if (first)
        {
            const QPixmap pix(":/Animation/images/jiaodizhu.png");
            info->setPixmap(pix.scaled(info->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));  // 叫地主
        }
        else
        {
            const QPixmap pix(":/Animation/images/qiangdizhu.png");
            info->setPixmap(pix.scaled(info->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));  // 抢地主
        }
    }

    info->show();

    // bet!=0：显示分数动画
    if (bet != 0)
    {
        this->showAnimation(GamePannel::WindowAnimation::BetScore, bet);  // 分数动画
    }

    // 播放叫分/抢分语音
    if (this->m_bgm)
    {
        this->m_bgm->playerRobLordMusic(bet, first, player->getGender());  // 语音
    }
}

// ============================= 出牌响应 =============================

void GamePannel::onResponsePlayCards(Player* player, const Cards& playCards)
{
    // 1) 隐藏上一位玩家的“不出”提示（沿用单机逻辑：prev 玩家）
    Player* prePlayer = player->getPrevPlayer();  // 上一家
    this->m_playerContextMap[prePlayer].infoLabel->hide();

    // 2) 空牌：表示“不出”
    if (playCards.empty())
    {
        this->m_playerContextMap[player].infoLabel->setPixmap(QPixmap(":/Animation/images/pass.png"));  // 不出
        this->m_playerContextMap[player].infoLabel->show();

        if (this->m_bgm)
        {
            this->m_bgm->passMusic(player->getGender());  // 不出语音
        }
        return;
    }

    // 3) 非空：先清理待压牌玩家的上一手（通过 pendingPlayer 来判断）
    Player* pendingPlayer = player->getPendingPlayer();  // 待压牌玩家
    if (pendingPlayer != nullptr && !this->m_playerContextMap[pendingPlayer].lastPlayCards.empty())
    {
        QVector<Card> cardList = this->m_playerContextMap[pendingPlayer].lastPlayCards.toOrderlyList();  // 上一手牌
        for (int i = 0; i < cardList.size(); ++i)
        {
            CardPanel* cp = this->m_cardMap[cardList[i]];  // 面板
            cp->hide();
        }
    }

    // 4) 将本次出牌记录为 lastPlayCards，并移动到出牌区域
    this->m_playerContextMap[player].lastPlayCards = playCards;  // 记录

    QRect playAreaRect = this->m_playerContextMap[player].playAreaRect;  // 出牌区域
    QVector<Card> vcards = playCards.toOrderlyList(Cards::SortType::Display);  // 展示排序

    int space = 24;  // 出牌堆叠间隔
    for (int i = 0; i < vcards.size(); ++i)
    {
        CardPanel* cp = this->m_cardMap[vcards[i]];
        cp->setFrontSide(true);  // 出牌永远显示正面

        if (this->m_playerContextMap[player].cardAlign == PlayerContext::CardAlign::Horizontal)
        {
            // 横向：居中
            int x = playAreaRect.left() + (playAreaRect.width() - (vcards.size() - 1) * space - this->cardSize.width()) / 2;  // x 起点
            int y = playAreaRect.top() + (playAreaRect.height() - this->cardSize.height()) / 2;  // y
            cp->move(x + i * space, y);  // 放置
        }
        else
        {
            // 纵向：居中
            int x = playAreaRect.left() + (playAreaRect.width() - this->cardSize.width()) / 2;  // x
            int y = playAreaRect.top() + (playAreaRect.height() - (vcards.size() - 1) * space - this->cardSize.height()) / 2;  // y 起点
            cp->move(x, y + i * space);  // 放置
        }

        cp->show();
        cp->raise();  // 置顶
    }

    // 5) 更新该玩家手牌布局（我：真实手牌；对手：背面牌堆）
    this->updateHandCardsPanel(player);  // 刷新

    // 6) 牌型动画（炸弹/飞机/顺子等）
    PlayHand ph(playCards);  // 牌型识别
    PlayHand::HandType type = ph.getType();  // 牌型
    switch (type)
    {
    case PlayHand::Hand_Plane:  // switch 分支标签：匹配该 case 值时执行
    case PlayHand::Hand_Plane_With_Singles:  // switch 分支标签：匹配该 case 值时执行
    case PlayHand::Hand_Plane_With_Pairs:  // switch 分支标签：匹配该 case 值时执行
        this->showAnimation(GamePannel::WindowAnimation::Plane);  // 飞机
        break;  // break：跳出当前 switch/循环
    case PlayHand::Hand_Seq_Pair:  // switch 分支标签：匹配该 case 值时执行
        this->showAnimation(GamePannel::WindowAnimation::SeqPair);  // 连对
        break;  // break：跳出当前 switch/循环
    case PlayHand::Hand_Seq_Single:  // switch 分支标签：匹配该 case 值时执行
        this->showAnimation(GamePannel::WindowAnimation::SeqSingle);  // 顺子
        break;  // break：跳出当前 switch/循环
    case PlayHand::Hand_Bomb:  // switch 分支标签：匹配该 case 值时执行
        this->showAnimation(GamePannel::WindowAnimation::Bomb);  // 炸弹
        break;  // break：跳出当前 switch/循环
    case PlayHand::Hand_Bomb_Jokers:  // switch 分支标签：匹配该 case 值时执行
        this->showAnimation(GamePannel::WindowAnimation::Joker);  // 王炸
        break;  // break：跳出当前 switch/循环
    default:  // switch 默认分支：未匹配任何 case 时执行
        break;  // break：跳出当前 switch/循环
    }

    // 7) 出牌语音（先手/后手）
    // 这里借用 pendingPlayer 规则：
    // - pendingPlayer == nullptr 或 pendingPlayer == player 视为“先手”
    bool first = (pendingPlayer == nullptr || pendingPlayer == player);  // 是否先手
    if (this->m_bgm)
    {
        this->m_bgm->playCardMusic(playCards, first, player->getGender());  // 语音
    }
}

// ============================= “出牌”按钮 =============================

// [函数说明]
// - 签名：void GamePannel::onUserPlayCards()
// - 作用：事件处理：响应 onUserPlayCards（用户操作/网络消息/计时器回调）
void GamePannel::onUserPlayCards()
{
    // ✅ 全局等待（重连中/等待对手重连）时禁止操作
    if (this->m_globalWaiting)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 只在 Playing 且轮到我时允许操作
    if (this->m_state != GameState::Playing)  // 状态检查
    {
        return;  // 非出牌阶段
    }
    if (this->m_currentTurnSeat != this->m_selfSeat)  // 回合检查
    {
        return;  // 不是我回合
    }
    if (this->m_selectedCardSet.isEmpty())  // 没选牌
    {
        return;  // 无牌可出
    }

    // 组装 Cards
    Cards playcards;  // 计划出牌
    for (auto it : this->m_selectedCardSet)  // 遍历选中集合
    {
        playcards.add(it->getCard());  // 加入该牌
    }

    // 牌型合法性检查（前置过滤，减少服务端报错）
    PlayHand ph(playcards);  // 牌型识别
    PlayHand::HandType type = ph.getType();
    if (type == PlayHand::Hand_Unknown)  // 非法牌型
    {
        return;  // 直接返回（可扩展提示动画）
    }

    // 能否压过上家（如果允许“不出”，说明当前不是先手）
    if (this->m_turnCanPass)  // 可以不出 => 有待压牌
    {
        // 断线重连后若缺少 last_play 快照，本地无法做 canBeat 校验，交给服务端判定
        if (!this->m_pendingInfoUntrusted)
        {
            if (!ph.canBeat(this->m_pendingCards))  // 压不过
            {
                return;  // 不允许出
            }
        }
    }

    // 关闭倒计时
    if (this->m_userTicking)
    {
        this->m_userTicking->stopTicking();  // 停止倒计时
    }

    // 发送到服务器：Cards -> QVector<int> card_id
    QVector<int> ids;  // 服务端牌 id 列表
    QVector<Card> list = playcards.toOrderlyList();  // 转为列表
    for (int i = 0; i < list.size(); ++i)  // 遍历
    {
        ids.push_back(this->serverIdFromCard(list[i]));  // 转换并加入
    }

    // 发送 play
    if (this->m_client)
    {
        this->m_client->sendPlay(ids);  // WebSocket 发送出牌
    }

    // 为避免重复点击，暂时切到空页（等服务器回包再切回）
    this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
}

// ============================= “不出”按钮 =============================

// [函数说明]
// - 签名：void GamePannel::onUserPassCards()
// - 作用：事件处理：响应 onUserPassCards（用户操作/网络消息/计时器回调）
void GamePannel::onUserPassCards()
{
    // ✅ 全局等待（重连中/等待对手重连）时禁止操作
    if (this->m_globalWaiting)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 只在 Playing 且轮到我时允许操作
    if (this->m_state != GameState::Playing)
    {
        return;  // 非出牌阶段
    }
    if (this->m_currentTurnSeat != this->m_selfSeat)
    {
        return;  // 不是我回合
    }

    // 只有 turn.can_pass == true 才允许“不出”
    if (!this->m_turnCanPass && !this->m_pendingInfoUntrusted)
    {
        return;  // 先手/清台时不可不出
    }

    // 关闭倒计时
    if (this->m_userTicking)
    {
        this->m_userTicking->stopTicking();  // 停止倒计时
    }

    // 发 pass
    if (this->m_client)
    {
        this->m_client->sendPass();  // WebSocket 发送不出
    }

    // 清空选中状态（视觉上复位）
    for (auto it : this->m_selectedCardSet)
    {
        it->setSelected(false);  // 取消选中
    }
    this->m_selectedCardSet.clear();
    this->updateHandCardsPanel(this->m_me);  // 刷新

    // 防止重复点击
    this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
}

// ============================= 倒计时超时：自动出/不出 =============================

// [函数说明]
// - 签名：void GamePannel::onUserTimeOut()
// - 作用：事件处理：响应 onUserTimeOut（用户操作/网络消息/计时器回调）
void GamePannel::onUserTimeOut()
{
    // ✅ 全局等待（重连中/等待对手重连）时禁止操作
    if (this->m_globalWaiting)
    {
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 只有轮到我才处理
    if (this->m_state != GameState::Playing)
    {
        return;  // 非出牌阶段
    }
    if (this->m_currentTurnSeat != this->m_selfSeat)
    {
        return;  // 不是我回合
    }

    // 能不出：直接不出
    if (this->m_turnCanPass)
    {
        this->onUserPassCards();  // 复用逻辑
        return;  // return：从当前函数返回（可携带返回值）
    }

    // 必须出牌：简单策略——出最小的一张单牌
    QVector<Card> list = this->m_me->getHandCards().toOrderlyList();  // 手牌列表（从小到大）
    if (list.isEmpty())
    {
        return;  // 没牌（理论不会发生）
    }

    QVector<int> ids;  // 服务端 id
    ids.push_back(this->serverIdFromCard(list.first()));  // 取最小一张

    if (this->m_client)
    {
        this->m_client->sendPlay(ids);  // 发出牌
    }

    this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);
}


// ============================= 结算面板 =============================

// [函数说明]
// - 签名：void GamePannel::showEndingPanel()
// - 作用：执行 showEndingPanel 的核心逻辑（关键步骤见函数体注释）
void GamePannel::showEndingPanel()
{
    // 进入结算状态
    this->setState(GameState::Finished);  // 状态

    // 我是否地主
    const bool isLord = (this->m_selfSeat == this->m_landlordSeat);

    // 我是否胜利
    const bool isWin = (this->m_lastWinnerSeat == this->m_selfSeat);


    EndingPanel* panel = new EndingPanel(isLord, isWin, this);  // 面板


    panel->move((this->width() - panel->width()) / 2, (this->height() - panel->height()) / 2);
    panel->raise();  // 置顶
    panel->show();

    panel->setScores(this->m_playerList[0]->getScore(), this->m_playerList[1]->getScore(), this->m_playerList[2]->getScore());

    // 点击“继续游戏”：返回匹配（相当于自动点“开始匹配”）

    connect(panel, &EndingPanel::continueGame, this, [=]()
        {
            panel->hide();
            panel->deleteLater();  // 销毁

            // 重置 UI
            this->resetRoundUi();  // 清理

            // 恢复背景音乐
            if (this->m_bgm)
            {
                this->m_bgm->startBGM();  // 继续播放 BGM
            }

            // 自动重新匹配
            if (this->m_client)
            {
                this->m_client->sendJoin();  // join
            }

            // UI 切回“开始页”，并显示“取消匹配”
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::StartGamePage);  // 回开始页
            this->ui.buttonGroup->setMatchMode(true);  // 匹配中按钮
            this->setState(GameState::Matching);  // 状态
        });
}
