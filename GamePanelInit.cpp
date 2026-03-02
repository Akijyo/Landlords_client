#include "GamePannel.h"

#include <QRandomGenerator>

// ============================= 初始化玩家（替代 GameControl） =============================

// [函数说明]
// - 签名：void GamePannel::initPlayers()
// - 作用：初始化 Players 相关组件/数据
void GamePannel::initPlayers()
{
    // 左玩家（UI 索引 0）
    Player* left = new Player(this);
    left->setType(Player::Type::Computer);  // 类型：非我（这里用 Robot 复用单机逻辑）
    left->setDirection(Player::Direction::Left);
    left->setName("左玩家");  // 默认名称
    left->setGender(QRandomGenerator::global()->bounded(2) == 0 ? Player::Gender::Male : Player::Gender::Female);  // 随机性别

    // 我（UI 索引 1）
    Player* me = new Player(this);
    me->setType(Player::Type::Human);  // 类型：我
    me->setDirection(Player::Direction::Right);  // 单机版用户是 Right（沿用）
    me->setName(this->m_username.isEmpty() ? QString("玩家%1").arg(this->m_userId) : this->m_username);
    me->setGender((this->m_userId % 2) == 0 ? Player::Gender::Male : Player::Gender::Female);  // 用 userId 奇偶做一个稳定性别

    // 右玩家（UI 索引 2）
    Player* right = new Player(this);
    right->setType(Player::Type::Computer);  // 类型：非我
    right->setDirection(Player::Direction::Right);
    right->setName("右玩家");  // 默认名称
    right->setGender(QRandomGenerator::global()->bounded(2) == 0 ? Player::Gender::Male : Player::Gender::Female);  // 随机性别

    // 形成循环链表（沿用单机的 prev/next 逻辑）
    left->setPrevPlayer(right);  // 左的上家是右
    left->setNextPlayer(me);  // 左的下家是我

    me->setPrevPlayer(left);  // 我的上家是左
    me->setNextPlayer(right);  // 我的下家是右

    right->setPrevPlayer(me);  // 右的上家是我
    right->setNextPlayer(left);  // 右的下家是左

    // 保存到列表：固定顺序 左/我/右
    this->m_playerList.clear();
    this->m_playerList << left << me << right;  // 填充

    this->m_me = me;  // 记录我

    // 连接“出牌信号”到 UI 响应（沿用单机）
    for (Player* p : this->m_playerList)  // 遍历三家
    {
        connect(p, &Player::sigPlayCards, this, &GamePannel::onResponsePlayCards);  // 出牌响应
    }
}

// ============================= 初始化卡牌（切图 + 面板映射） =============================

// [函数说明]
// - 签名：void GamePannel::initCardsData()
// - 作用：初始化 CardsData 相关组件/数据
void GamePannel::initCardsData()
{
    // 1) 读取整张 cards.png
    QPixmap pixmap(":/Animation/images/card.png");  // 扑克牌大图

    // 2) 花色在资源图中的行顺序：方块/梅花/红桃/黑桃
    int suitIndex[4] = { 2, 3, 1, 4 };  // CardSuit 枚举值映射到切图行

    // 3) 手牌尺寸（固定使用资源图的切片尺寸）
    // 计算每个卡牌的大小
    this->cardSize.setWidth(pixmap.width() / 13);  // 宽度为图片宽度的1/13
    this->cardSize.setHeight(pixmap.height() / 5);  // 高度为图片高度的1/5

    // 4）分割背景图
    this->m_cardBackImage = pixmap.copy(2 * this->cardSize.width(), 4 * this->cardSize.height(), this->cardSize.width(), this->cardSize.height());

    // 5）分割大小王
    Card bigJoker(Card::CardSuit::Suit_end, Card::CardPoint::Card_BigJoker);
    this->cropCardImages(pixmap, this->cardSize.width(), 4 * this->cardSize.height(), bigJoker);

    Card smallJoker(Card::CardSuit::Suit_end, Card::CardPoint::Card_Joker);
    this->cropCardImages(pixmap, 0, 4 * this->cardSize.height(), smallJoker);

    // 6) 按点数 + 花色切割 52 张
    for (int i = 0;i < 4;i++)  // 花色循环
    {
        for (int j = 0;j < 13;j++)  // 点数循环
        {
            Card c(Card::CardSuit(suitIndex[i]), Card::CardPoint(j + 1));  // 根据映射数组获取正确的花色
            this->cropCardImages(pixmap, j * this->cardSize.width(), i * this->cardSize.height(), c);
        }
    }
}


void GamePannel::cropCardImages(QPixmap& pixmap, int x, int y, Card& c)
{
    QPixmap sub = pixmap.copy(x, y, this->cardSize.width(), this->cardSize.height());  // 切割图片
    CardPanel* cardPanel = new CardPanel(this);
    cardPanel->setImages(sub, this->m_cardBackImage);  // 设置卡牌窗口的正反面图片
    cardPanel->setCard(c);
    cardPanel->hide();  // 卡牌窗口最开始隐藏
    this->m_cardMap.insert(c, cardPanel);  // 将卡牌与卡牌窗口绑定
    // 安装事件过滤器，用于实现卡牌的单选/拖选功能
    cardPanel->installEventFilter(this);
}

// ============================= 初始化按钮组（联机版） =============================

// [函数说明]
// - 签名：void GamePannel::initButtonGroup()
// - 作用：初始化 ButtonGroup 相关组件/数据
void GamePannel::initButtonGroup()
{
    this->ui.buttonGroup->initButton();
    this->ui.buttonGroup->setCurrentPage(ButtonGroup::StartGamePage);  // 初始：开始匹配
    this->ui.buttonGroup->setMatchMode(false);  // 初始：未匹配

    // 开始匹配

    connect(this->ui.buttonGroup, &ButtonGroup::sigStartMatch, this, [=]()
        {
            if (!this->m_client)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }
            this->m_client->sendJoin();  // join 进入匹配队列
            this->ui.buttonGroup->setMatchMode(true);  // UI 变为“取消匹配”
            this->setState(GameState::Matching);  // 状态：匹配中
        });

    // 取消匹配

    connect(this->ui.buttonGroup, &ButtonGroup::sigCancelMatch, this, [=]()
        {
            if (!this->m_client)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }
            this->m_client->sendCancelMatch();  // cancel_match
            this->ui.buttonGroup->setMatchMode(false);  // UI 变回“开始匹配”
            this->setState(GameState::Lobby);  // 回大厅
        });

    // 准备

    connect(this->ui.buttonGroup, &ButtonGroup::sigReady, this, [=]()
        {
            if (!this->m_client)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }
            this->m_client->sendReady();  // ready
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);  // 准备后等待
        });

    // 出牌/不出
    connect(this->ui.buttonGroup, &ButtonGroup::sigPlayCards, this, &GamePannel::onUserPlayCards);
    connect(this->ui.buttonGroup, &ButtonGroup::sigRefuseCards, this, &GamePannel::onUserPassCards);

    // 叫分/抢地主（bet：0/1/2/3）

    connect(this->ui.buttonGroup, &ButtonGroup::sigGrabLord, this, [=](int bet, bool /*first*/)
        {
            if (!this->m_client)
            {
                return;  // return：从当前函数返回（可携带返回值）
            }
            this->m_client->sendCall(bet);  // call
            this->ui.buttonGroup->setCurrentPage(ButtonGroup::EmptyPage);  // 等待下一轮
        });
}

// ============================= 初始化玩家 UI 上下文 =============================

// [函数说明]
// - 签名：void GamePannel::initPlayerContext()
// - 作用：初始化 PlayerContext 相关组件/数据
void GamePannel::initPlayerContext()
{
    // 手牌区域：左 / 我 / 右
    const QRect cardsRect[] =
    {
        QRect(90, 130, 100, height() - 200),  // 左玩家
        QRect(250, rect().bottom() - 120, width() - 500, 100),  // 我
        QRect(rect().right() - 190, 130, 100, height() - 200)  // 右玩家
    };

    // 出牌区域：左 / 我 / 右
    const QRect playHandRect[] =
    {
        QRect(260, 150, 100, 100),  // 左玩家
        QRect(150, rect().bottom() - 290, width() - 300, 105),  // 我
        QRect(rect().right() - 360, 150, 100, 100)  // 右玩家
    };

    // 头像位置：左 / 我 / 右
    const QPoint roleImgPos[] =
    {
        QPoint(cardsRect[0].left() - 80, cardsRect[0].height() / 2 + 20),  // 左
        QPoint(cardsRect[1].right() - 10, cardsRect[1].top() - 10),  // 我
        QPoint(cardsRect[2].right() + 10, cardsRect[2].height() / 2 + 20)  // 右
    };

    // 依次初始化三家上下文
    for (int i = 0; i < this->m_playerList.size(); ++i)
    {
        Player* p = this->m_playerList[i];  // 当前玩家
        PlayerContext ctx;  // 上下文

        ctx.cardAreaRect = cardsRect[i];  // 手牌区
        ctx.playAreaRect = playHandRect[i];  // 出牌区

        ctx.infoLabel = new QLabel(this);
        ctx.infoLabel->resize(160, 98);  // 固定大小
        ctx.infoLabel->move(playHandRect[i].left() + (playHandRect[i].width() - ctx.infoLabel->width()) / 2,
            playHandRect[i].top() + (playHandRect[i].height() - ctx.infoLabel->height()) / 2);  // 将提示信息移动到出牌区域的中心
        ctx.infoLabel->hide();

        ctx.roleImage = new QLabel(this);
        ctx.roleImage->resize(84, 120);
        ctx.roleImage->hide();
        ctx.roleImage->move(roleImgPos[i]);

        if (i == 1)  // 我
        {
            ctx.cardAlign = PlayerContext::Horizontal;  // 横向
            ctx.isFrontSide = true;
        }
        else  // 对手
        {
            ctx.cardAlign = PlayerContext::Vertical;  // 纵向
            ctx.isFrontSide = false;  // 手里只显示背面牌堆
        }

        // 保存上下文
        this->m_playerContextMap.insert(p, ctx);
    }
}

// ============================= 初始化场景牌面（牌堆/移动牌/地主牌） =============================

// [函数说明]
// - 签名：void GamePannel::initCardsScene()
// - 作用：初始化 CardsScene 相关组件/数据
void GamePannel::initCardsScene()
{
    // 1) 中心牌堆
    this->m_baseCardPanel = new CardPanel(this);  // 牌堆面板
    this->m_baseCardPanel->setImages(this->m_cardBackImage, this->m_cardBackImage);  // 正反都背面

    // 2) 发牌移动牌（移动过程中只显示背面）
    this->m_moveCardPanel = new CardPanel(this);
    this->m_moveCardPanel->setImages(this->m_cardBackImage, this->m_cardBackImage);
    this->m_moveCardPanel->hide();

    // 3) 顶部三张地主牌（默认背面，叫分结束再翻）
    for (int i = 0; i < 3; ++i)
    {
        CardPanel* cp = new CardPanel(this);
        cp->setImages(this->m_cardBackImage, this->m_cardBackImage);
        cp->setFrontSide(false);
        cp->hide();
        this->m_lordCardPanelList.append(cp);
    }

    // 4) 三张“飞牌动画用”的移动面板
    for (int i = 0; i < 3; ++i)
    {
        CardPanel* cp = new CardPanel(this);
        cp->setImages(this->m_cardBackImage, this->m_cardBackImage);
        cp->setFrontSide(false);
        cp->hide();
        this->m_lordMovingPanels.append(cp);
    }

    // 5) 计算位置
    QPoint baseCardPos((this->width() - this->cardSize.width()) / 2,
        (this->height() - this->cardSize.height()) / 2 - 50);  // 窗口中心偏上

    this->m_baseCardPos = baseCardPos;  // 保存
    this->m_baseCardPanel->move(baseCardPos);  // 牌堆位置
    this->m_moveCardPanel->move(baseCardPos);  // 移动牌初始位置

    // 顶部三张地主牌：居中排列
    int baseX = (this->width() - (3 * this->cardSize.width() + 2 * 10)) / 2;  // 最左 x
    for (int i = 0; i < 3; ++i)
    {
        this->m_lordCardPanelList[i]->move(baseX + i * (this->cardSize.width() + 10), 20);  // 放置
    }
}

// ============================= 初始化倒计时 =============================

// [函数说明]
// - 签名：void GamePannel::initUserTicking()
// - 作用：初始化 UserTicking 相关组件/数据
void GamePannel::initUserTicking()
{
    this->m_userTicking = new Ticking(this);  // 新建倒计时控件

    // 放到窗口中央偏下
    this->m_userTicking->move((this->width() - this->m_userTicking->width()) / 2,
        (this->height() - this->m_userTicking->height()) / 2 + 30);

    // 剩 5 秒报警音

    connect(this->m_userTicking, &Ticking::sigNoMuchTime, this, [=]()
        {
            if (this->m_bgm)
            {
                this->m_bgm->alertMusic();  // 警告音
            }
        });

    // 时间到：联机版需要“自动出/不出”
    connect(this->m_userTicking, &Ticking::sigTimeout, this, &GamePannel::onUserTimeOut);
}

// ============================= 初始化断线重连遮罩/定时器 =============================

// [函数说明]
// - 签名：void GamePannel::initReconnectUi()
// - 作用：初始化 ReconnectUi 相关组件/数据
void GamePannel::initReconnectUi()
{
    // 1) 等待遮罩：覆盖整个窗口（窗口固定 1280x720，因此几何无需频繁刷新）
    this->m_waitOverlay = new QLabel(this);
    this->m_waitOverlay->setGeometry(this->rect());
    this->m_waitOverlay->setAlignment(Qt::AlignCenter);
    this->m_waitOverlay->setWordWrap(true);
    this->m_waitOverlay->setStyleSheet(
        "background:rgba(0,0,0,160);"
        "color:white;"
        "font-size:22px;"
        "padding:16px;"
    );
    this->m_waitOverlay->hide();

    // 2) 自动重连 timer：间隔会在 onReconnectTick 内动态退避
    this->m_reconnectTimer = new QTimer(this);
    this->m_reconnectTimer->setInterval(1000);
    connect(this->m_reconnectTimer, &QTimer::timeout, this, &GamePannel::onReconnectTick);
}
