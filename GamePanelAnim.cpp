#include "GamePannel.h"                                                   // 主窗口

#include <QPropertyAnimation>                                              // 属性动画
#include <QRandomGenerator>                                               // 随机数
#include <QTimer>                                                         // 单次定时

#include <QParallelAnimationGroup>                                          // 并行动画

// ============================================================================
// GamePanelAnim.cpp
// ----------------------------------------------------------------------------
// ✅ 联机版动画实现：
//   1) 发牌动画：中心牌堆 -> 3 个玩家
//   2) 底牌飞行动画：中心 -> 顶部三张底牌
//   3) 地主牌飞行动画：顶部底牌 -> 地主手牌区域
//
// 说明：
//   - 服务端只下发“我”的手牌（17/20），对手牌面未知。
//   - 因此对手手牌用“背面牌堆数量”表示。
// ============================================================================

// ============================= 预绑定底牌面板 =============================
void GamePannel::prepareBottomCardPanels()
{
    // 底牌三张（如果服务器异常没给够，也要安全处理）
    for (int i = 0; i < this->m_lordCardPanelList.size(); ++i)
    {
        CardPanel* cp = this->m_lordCardPanelList[i];                        // 底牌面板
        if (!cp)
        {
            continue;
        }

        // 默认背面显示
        cp->setFrontSide(false);                                             // 背面
        cp->setImages(this->m_cardBackImage, this->m_cardBackImage);            // 背面图

        // 如果有底牌数据：绑定正面图（后续翻面用）
        if (i < this->m_bottomCards.size())
        {
            const Card c = this->m_bottomCards[i];                           // 底牌
            if (this->m_cardMap.contains(c))
            {
                // 用卡牌面板的正面图作为底牌正面图
                cp->setImages(this->m_cardMap[c]->getFrontImage(), this->m_cardBackImage);
            }
        }

        // 显示在顶部位置（但仍是背面）
        cp->hide();                                                          // 显示
        cp->raise();                                                         // 置顶
    }
}

// ============================= 发牌动画（逐张） =============================
void GamePannel::startDealCardAnimation()
{
    // 发牌总共 51 张（3*17）
    if (this->m_dealStep >= 51)
    {
        // 发牌完成：底牌飞到顶部（三张背面）
        this->m_inDealAnim = false;                                          // 发牌动画结束
		this->m_bgm->stopDispatchMusic();                                    // 停止发牌背景音
        this->startBaseToLordAnimation();                                    // 底牌飞到顶部
        return;
    }

    // 计算当前要发给哪一个 seat（服务端规则：i%3）
    const int targetSeat = (this->m_dealStep % 3);                           // seat=0/1/2
    Player* targetPlayer = this->playerFromSeat(targetSeat);                 // seat->Player

    // 兜底：映射未完成时不做动画
    //if (!targetPlayer)
    //{
    //    this->m_dealStep++;                                                  // 继续
    //    QTimer::singleShot(0, this, &GamePannel::startDealCardAnimation);    // 递归
    //    return;
    //}

    // 目标位置：按照 UI 位置计算
    const int uiIdx = this->uiIndexFromSeat(targetSeat);                     // 0/1/2
    QPoint endPos;                                                          // 动画终点
    const QRect area = this->m_playerContextMap[targetPlayer].cardAreaRect;  // 该玩家手牌区域

    // 与单机版保持一致：
    //  0=左：水平向左；1=我：向下；2=右：水平向右
    if (uiIdx == 0)
    {
        endPos.setX(area.right() - this->cardSize.width());                  // 右侧靠内
        endPos.setY(this->m_baseCardPos.y());                                // y 对齐牌堆
    }
    else if (uiIdx == 1)
    {
        endPos.setX(this->m_baseCardPos.x());                                // x 对齐牌堆
        endPos.setY(area.top() - this->cardSize.height());                   // 向下到手牌区
    }
    else
    {
        endPos.setX(area.left());                                            // 左侧
        endPos.setY(this->m_baseCardPos.y());                                // y 对齐牌堆
    }

    // 创建移动动画
    QPropertyAnimation* ani = new QPropertyAnimation(this->m_moveCardPanel, "pos", this);
    ani->setDuration(140);                                                   // 时长（和单机一致）
    ani->setStartValue(this->m_baseCardPos);                                 // 起点：中心牌堆
    ani->setEndValue(endPos);                                                // 终点
    ani->setEasingCurve(QEasingCurve::Linear);                               // 线性

    // 移动牌面板使用“背面牌”外观
    this->m_moveCardPanel->setFrontSide(false);                              // 背面
    this->m_moveCardPanel->setImages(this->m_cardBackImage, this->m_cardBackImage);
    this->m_moveCardPanel->move(this->m_baseCardPos);                        // 放回起点
    this->m_moveCardPanel->show();                                           // 显示
    this->m_moveCardPanel->raise();                                          // 置顶

    // 动画完成：真正把牌“发到手里”
    connect(ani, &QPropertyAnimation::finished, this, [=]()
    {
        this->m_moveCardPanel->hide();                                       // 隐藏移动牌

        // 目标是我：把真实卡牌加入手牌，并刷新手牌面板
        if (targetSeat == this->m_selfSeat)
        {
            // 安全：防止服务器手牌数不足
            if (this->m_myDealIndex < this->m_myDealCards.size())
            {
                const Card c = this->m_myDealCards[this->m_myDealIndex++];  // 取下一张牌
                this->m_me->storeDealCard(c);                                 // 存入手牌

                // 卡牌面板归属为我
                if (this->m_cardMap.contains(c))
                {
                    this->m_cardMap[c]->setOwner(this->m_me);               // 归属
                }

                // 仅处理这一张：实现“手牌数 +1”的效果
                Cards one;
                one.add(c);
                this->disposHandCards(this->m_me, one);                      // 将牌摆到手牌区域
            }
        }
        else
        {
            // 对手：只增加“背面牌堆数量”
            if (targetSeat == this->leftSeat())
            {
                this->setOpponentHandCount(targetSeat, this->m_leftBackPanels.size() + 1);
            }
            else if (targetSeat == this->rightSeat())
            {
                this->setOpponentHandCount(targetSeat, this->m_rightBackPanels.size() + 1);
            }
        }

        // 下一张
        this->m_dealStep++;                                                  // 已发牌数 +1
        this->startDealCardAnimation();                                      // 递归下一张
    });

    ani->start(QAbstractAnimation::DeleteWhenStopped);                        // 动画结束自动释放
}

// ============================= 底牌：中心 -> 顶部三张 =============================
void GamePannel::startBaseToLordAnimation()
{
    // 隐藏中心牌堆（防止与底牌动画叠加）
    this->m_baseCardPanel->hide();                                           // 隐藏中心牌堆

    // 顶部三张底牌目标位置（与单机一致：居中排列）
    const int gap = 10;                                                     // 间距
    const int totalW = 3 * this->cardSize.width() + 2 * gap;                // 总宽
    const int baseX = (this->width() - totalW) / 2;                         // 起始 x

    QVector<QPoint> endPosList;                                             // 终点列表
    for (int i = 0; i < 3; ++i)
    {
        endPosList.push_back(QPoint(baseX + i * (this->cardSize.width() + gap), 20));
    }

    // 使用三张临时移动牌（背面）做飞行动画
    if (this->m_lordMovingPanels.size() < 3)
    {
        for (int i = 0; i < 3; ++i)
        {
            CardPanel* cp = new CardPanel(this);                             // 创建移动面板
            cp->setFrontSide(false);                                         // 背面
            cp->setImages(this->m_cardBackImage, this->m_cardBackImage);        // 背面图
            cp->move(this->m_baseCardPos);                                   // 起点
            cp->hide();                                                      // 默认隐藏
            this->m_lordMovingPanels.push_back(cp);                          // 保存
        }
    }

    // 并行动画（3 张一起飞）
    QParallelAnimationGroup* group = new QParallelAnimationGroup(this);
    for (int i = 0; i < 3; ++i)
    {
        CardPanel* cp = this->m_lordMovingPanels[i];                         // 移动面板
        cp->move(this->m_baseCardPos);                                       // 起点
        cp->show();                                                         // 显示
        cp->raise();                                                        // 置顶

        QPropertyAnimation* ani = new QPropertyAnimation(cp, "pos", this);
        ani->setDuration(200);                                               // 时长
        ani->setStartValue(this->m_baseCardPos);                             // 起点
        ani->setEndValue(endPosList[i]);                                     // 终点
        ani->setEasingCurve(QEasingCurve::Linear);                           // 线性
        group->addAnimation(ani);                                            // 加入组
    }

    connect(group, &QParallelAnimationGroup::finished, this, [=]()
    {
        // 隐藏移动牌
        for (auto* cp : this->m_lordMovingPanels)
        {
            cp->hide();                                                      // 隐藏
        }

        // 显示顶部底牌面板（背面）
        for (int i = 0; i < this->m_lordCardPanelList.size(); ++i)
        {
            this->m_lordCardPanelList[i]->setFrontSide(false);              // 背面
            this->m_lordCardPanelList[i]->show();                            // 显示
            this->m_lordCardPanelList[i]->raise();                           // 置顶
        }

        // ✅ 发牌阶段完全结束后，如果服务端已提前发来 call_turn/turn，则此处处理缓存
        this->applyPendingTurnAfterAnim();                                   // 处理缓存
    });

    group->start(QAbstractAnimation::DeleteWhenStopped);
}

// ============================= 地主牌：顶部 -> 地主手牌 =============================
void GamePannel::startLordToHandAnimation()
{
    // 若地主 seat 不合法，直接结束动画标记
    if (this->m_landlordSeat < 0 || this->m_landlordSeat >= 3)
    {
        this->m_inLordAnim = false;                                          // 结束
        this->applyPendingTurnAfterAnim();                                   // 继续缓存回合
        return;
    }

    // 1) 先把顶部底牌翻到正面（展示底牌内容）
    for (int i = 0; i < this->m_lordCardPanelList.size(); ++i)
    {
        CardPanel* top = this->m_lordCardPanelList[i];                       // 顶部底牌
        if (!top)
        {
            continue;
        }

        // 如果有底牌数据：显示正面
        if (i < this->m_bottomCards.size() && this->m_cardMap.contains(this->m_bottomCards[i]))
        {
            top->setImages(this->m_cardMap[this->m_bottomCards[i]]->getFrontImage(), this->m_cardBackImage);
            top->setFrontSide(true);                                         // 正面
        }
        top->show();                                                        // 显示
        top->raise();                                                       // 置顶
    }

    // 2) 计算地主手牌区域终点
    Player* lordPlayer = this->playerFromSeat(this->m_landlordSeat);         // 地主玩家
    if (!lordPlayer)
    {
        this->m_inLordAnim = false;
        this->applyPendingTurnAfterAnim();
        return;
    }

    const QRect area = this->m_playerContextMap[lordPlayer].cardAreaRect;    // 地主手牌区域
    const int uiIdx = this->uiIndexFromSeat(this->m_landlordSeat);           // UI 索引

    QPoint endPos;                                                          // 终点
    if (uiIdx == 0)
    {
        endPos.setX(area.right() - this->cardSize.width());                  // 左玩家：向左
        endPos.setY(this->m_baseCardPos.y());
    }
    else if (uiIdx == 1)
    {
        endPos.setX(this->m_baseCardPos.x());                                // 我：向下
        endPos.setY(area.top() - this->cardSize.height());
    }
    else
    {
        endPos.setX(area.left());                                            // 右玩家：向右
        endPos.setY(this->m_baseCardPos.y());
    }

    // 3) 使用三张移动牌（正面）飞向地主
    if (this->m_lordMovingPanels.size() < 3)
    {
        // 理论上 startBaseToLordAnimation 已创建，这里做防御
        for (int i = this->m_lordMovingPanels.size(); i < 3; ++i)
        {
            CardPanel* cp = new CardPanel(this);
            cp->hide();
            this->m_lordMovingPanels.push_back(cp);
        }
    }

    // 让移动牌初始位于顶部底牌位置，并显示正面
    QParallelAnimationGroup* group = new QParallelAnimationGroup(this);
    for (int i = 0; i < 3; ++i)
    {
        CardPanel* mv = this->m_lordMovingPanels[i];                         // 移动牌
        CardPanel* top = this->m_lordCardPanelList[i];                       // 顶部底牌

        // 取顶部位置
        const QPoint startPos = top ? top->pos() : QPoint(this->width() / 2, 20);

        // 设置正面图片
        if (i < this->m_bottomCards.size() && this->m_cardMap.contains(this->m_bottomCards[i]))
        {
            mv->setImages(this->m_cardMap[this->m_bottomCards[i]]->getFrontImage(), this->m_cardBackImage);
            mv->setFrontSide(true);
        }
        else
        {
            mv->setImages(this->m_cardBackImage, this->m_cardBackImage);
            mv->setFrontSide(false);
        }

        mv->move(startPos);                                                  // 起点
        mv->show();                                                         // 显示
        mv->raise();                                                        // 置顶

        QPropertyAnimation* ani = new QPropertyAnimation(mv, "pos", this);
        ani->setDuration(250);                                               // 时长
        ani->setStartValue(startPos);                                        // 起点
        ani->setEndValue(endPos);                                            // 终点
        ani->setEasingCurve(QEasingCurve::Linear);                           // 线性
        group->addAnimation(ani);
    }

    connect(group, &QParallelAnimationGroup::finished, this, [=]()
    {
        // 隐藏移动牌
        for (auto* mv : this->m_lordMovingPanels)
        {
            mv->hide();                                                      // 隐藏
        }

        // ✅ 展示角色头像（地主/农民）
        this->showPlayerRoleImage();                                         // 显示身份

        // 对手地主：手牌数量 +3（实际牌面未知）
        if (this->m_landlordSeat != this->m_selfSeat)
        {
            this->setOpponentHandCount(this->m_landlordSeat, 20);            // 地主=20
        }

        // 动画结束标记
        this->m_inLordAnim = false;                                          // 结束

        //隐藏提示
		this->m_animation->hide();                                            // 隐藏动画
		for (int i = 0; i < 3; ++i)
        {
            Player* p = this->playerFromSeat(i);
            if (p)
            {
                this->m_playerContextMap[p].infoLabel->hide();              // 隐藏提示
            }
        }

        // 若服务端提前发了 turn，则现在处理
        this->applyPendingTurnAfterAnim();                                   // 处理缓存回合
    });

    group->start(QAbstractAnimation::DeleteWhenStopped);
}

// ============================= 显示玩家头像（地主/农民） =============================
void GamePannel::showPlayerRoleImage()
{
    // 头像素材列表（与单机一致）
    QVector<QString> lordMale;
    QVector<QString> lordFemale;
    QVector<QString> farmerMale;
    QVector<QString> farmerFemale;

    lordMale   << ":/Player/images/lord_man_1.png"   << ":/Player/images/lord_man_2.png";
    lordFemale << ":/Player/images/lord_woman_1.png" << ":/Player/images/lord_woman_2.png";
    farmerMale << ":/Player/images/farmer_man_1.png" << ":/Player/images/farmer_man_2.png";
    farmerFemale << ":/Player/images/farmer_woman_1.png" << ":/Player/images/farmer_woman_2.png";

    for (Player* p : this->m_playerList)
    {
        const int seat = this->seatFromPlayer(p);                            // 获取 seat
        const bool isLord = (seat == this->m_landlordSeat);                  // 是否地主

        // 随机取一张（保持单机风格）
        const int idx = QRandomGenerator::global()->bounded(2);

        QString path;                                                        // 图片路径
        if (isLord)
        {
            path = (p->getGender() == Player::Male) ? lordMale[idx] : lordFemale[idx];
            p->setRole(Player::Lord);
        }
        else
        {
            path = (p->getGender() == Player::Male) ? farmerMale[idx] : farmerFemale[idx];
            p->setRole(Player::Farmer);
        }

        QPixmap pix;
        pix.load(path);                                                      // 加载
        QLabel* role = this->m_playerContextMap[p].roleImage;                // 头像 QLabel
        role->setPixmap(pix.scaled(role->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        role->show();                                                        // 显示
    }
}

// ============================= 特效动画：叫分/炸弹/顺子... =============================
void GamePannel::showAnimation(WindowAnimation type, int bet)
{
    switch (type)
    {
    case GamePannel::BetScore:
    {
        //固定为分数图片的大小
        this->m_animation->setFixedSize(160, 98);
        //确定地主分数显示位置
        this->m_animation->move((this->width() - this->m_animation->width()) / 2, (this->height() - this->m_animation->height()) / 2 - 65);
        //显示
        this->m_animation->showBetAnimation(bet);
        break;
    }
    case GamePannel::Joker:
    {
        //固定为王炸图片的大小
        this->m_animation->setFixedSize(250, 200);
        //确定王炸显示位置
        this->m_animation->move((this->width() - this->m_animation->width()) / 2, (this->height() - this->m_animation->height()) / 2 - 70);
        //显示
        this->m_animation->showJokerAnimation();
    }
    break;
    case GamePannel::Bomb:
    {
        //固定为炸弹图片的大小
        this->m_animation->setFixedSize(180, 200);
        //确定炸弹显示位置
        this->m_animation->move((this->width() - this->m_animation->width()) / 2, (this->height() - this->m_animation->height()) / 2 - 70);
        //显示
        this->m_animation->showBombAnimation();
    }
    break;
    case GamePannel::Plane:
    {
        //固定为飞机图片的大小
        this->m_animation->setFixedSize(800, 75);
        //确定飞机显示位置
        this->m_animation->move((this->width() - this->m_animation->width()) / 2, 200);
        //显示
        this->m_animation->showPlaneAnimation();
    }
    break;
    case GamePannel::SeqSingle:
    {
        //固定位顺子图片的大小
        this->m_animation->setFixedSize(250, 150);
        //确定顺子显示位置
        this->m_animation->move((this->width() - this->m_animation->width()) / 2, 200);
        //显示
        this->m_animation->showSeqSingleAnimation();
    }
    break;
    case GamePannel::SeqPair:
    {
        //固定为连对图片的大小
        this->m_animation->setFixedSize(250, 150);
        //确定连对显示位置
        this->m_animation->move((this->width() - this->m_animation->width()) / 2, 200);
        //显示
        this->m_animation->showSeqPairAnimation();
    }
    break;
    default:
        break;
    }
    this->m_animation->show();
    this->m_animation->raise();
}

