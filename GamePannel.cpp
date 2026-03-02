#include "GamePannel.h"                               // 本类头文件

#include <QPainter>                                    // 绘制背景
#include <QRandomGenerator>                            // 随机数（随机背景/性别）
#include <QMouseEvent>                                 // 鼠标事件
#include <QMessageBox>                                 // 弹框提示

/*
 * 构造函数（联机版）
 * ----------------
 * 这里保留单机版的 UI 初始化顺序（背景/按钮/卡牌/场景），
 * 并在最后初始化网络并连接服务器。
 */
GamePannel::GamePannel(const QString& host,int port,const QString& username,const QString& token,qint64 userId,QWidget* parent)
    : QMainWindow(parent)                              // 初始化 QMainWindow
    , m_host(host)                                     // 保存 host
    , m_port(port)                                     // 保存 port
    , m_username(username)                             // 保存用户名
    , m_token(token)                                   // 保存 token
    , m_userId(userId)                                 // 保存 userId
{
    ui.setupUi(this);                                  // 加载 .ui

    // ======================== 1) 背景 ========================
    int bgIndex = QRandomGenerator::global()->bounded(10);                 // 0~9
    QString bgPath = QString(":/Background/images/background-%1.png").arg(bgIndex + 1); // 路径
    m_background.load(bgPath);                                            // 加载背景

    // ======================== 2) 窗口属性 ========================
    this->setWindowTitle("欢乐斗地主");                                    // 标题
    this->setFixedSize(1000, 650);                                        // 固定大小
    this->ui.mainToolBar->hide();                                         // 隐藏工具栏

    // ======================== 3) 初始化玩家（不再使用 GameControl） ========================
    this->initPlayers();                                                  // 3 个玩家对象

    // ======================== 4) 分数面板初始化 ========================
    this->updatePlayerScores();                                           // 初始 0 分

    // ======================== 5) 切割卡牌图片 ========================
    this->initCardsData();                                                // 建立 Card -> CardPanel

    // ======================== 6) 初始化按钮组 ========================
    this->initButtonGroup();                                              // 匹配/准备/叫分/出牌

    // ======================== 7) 初始化玩家上下文 ========================
    this->initPlayerContext();                                            // 手牌区/出牌区/提示标签

    // ======================== 8) 初始化场景牌面 ========================
    this->initCardsScene();                                               // 牌堆/移动牌/地主牌

    // ======================== 9) 倒计时 ========================
    this->initUserTicking();                                              // 用户倒计时窗口

    // ======================== 9.5) 断线重连 UI/Timer ========================
    this->initReconnectUi();                                              // 遮罩 + 自动重连定时器

    // ======================== 10) 动画/拖选/事件过滤 ========================
    this->m_animation = new Animation(this);                              // 动画特效
    this->m_dragActive = false;                                           // 拖选未激活
    this->m_dragTargetSelected = false;                                   // 目标选中状态
    this->installEventFilter(this);                                       // 主窗口安装事件过滤

    // ======================== 11) 音乐 ========================
    this->m_bgm = new BGMcontrol(this);                                   // BGM 控制
    this->m_bgm->startBGM();                                              // 进入大厅就播放背景音乐

    // ======================== 12) 网络 ========================
    this->initNetwork();                                                  // 连接 WebSocket

    // 初始状态：大厅
    this->setState(GameState::Lobby);                                     // 显示“开始匹配”
}

GamePannel::~GamePannel()
{
}

// 绘制背景
void GamePannel::paintEvent(QPaintEvent*)
{
    QPainter painter(this);                                               // 画笔
    painter.drawPixmap(this->rect(), this->m_background);                 // 贴满窗口
}

/*
 * eventFilter：选牌/拖选
 * --------------------
 * 逻辑基本沿用单机版：
 *  - 仅在 Playing 状态
 *  - 且按钮页为“出牌页”
 *  - 且只允许选择“我”的手牌
 */
bool GamePannel::eventFilter(QObject* obj, QEvent* event)
{
    // 只关心鼠标事件（其余直接交给父类）
    if (event->type() != QEvent::MouseButtonPress &&
        event->type() != QEvent::MouseButtonDblClick &&
        event->type() != QEvent::MouseMove &&
        event->type() != QEvent::MouseButtonRelease)
    {
        return QMainWindow::eventFilter(obj, event);                      // 默认处理
    }

    // 仅在出牌阶段允许选牌
    if (this->m_state != GameState::Playing)
    {
        return QMainWindow::eventFilter(obj, event);                      // 非 Playing 不处理
    }

    // 仅在“出牌/不出”页面允许选牌
    if (this->ui.buttonGroup->getCurrentPage() != ButtonGroup::OnlyPlayCardsPage &&
        this->ui.buttonGroup->getCurrentPage() != ButtonGroup::PlayAndRefusePage)
    {
        return QMainWindow::eventFilter(obj, event);                      // 不是出牌页不处理
    }

    // 如果当前不是轮到我，也不允许选牌（避免误操作）
    if (this->m_currentTurnSeat != this->m_selfSeat)
    {
        return QMainWindow::eventFilter(obj, event);                      // 不是我回合
    }

    CardPanel* cardPanel = qobject_cast<CardPanel*>(obj);                 // 尝试把对象当做 CardPanel
    const bool isMainWindow = (obj == this);                              // 是否主窗口事件

    // -------------------- 情况 1：直接点在某张牌上 --------------------
    if (cardPanel != nullptr)
    {
        // 仅允许操作“我的牌”
        if (cardPanel->getOwner() != this->m_me)
        {
            return QMainWindow::eventFilter(obj, event);                  // 非本人牌
        }

        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        {
            auto* me = static_cast<QMouseEvent*>(event);                  // 转鼠标事件
            if (me->button() != Qt::LeftButton)                           // 只处理左键
            {
                break;                                                    // 其他键忽略
            }

            // 单击：立即切换该牌选中状态
            this->m_curSelCard = cardPanel;                               // 记录当前牌
            this->m_dragActive = false;                                   // 未进入拖选
            this->m_dragTargetSelected = !cardPanel->isSelected();        // 目标状态取反

            cardPanel->setSelected(this->m_dragTargetSelected);           // 设置选中/取消
            if (this->m_dragTargetSelected)
            {
                this->m_selectedCardSet.insert(cardPanel);               // 加入选中集合
            }
            else
            {
                this->m_selectedCardSet.remove(cardPanel);               // 移出选中集合
            }

            this->updateHandCardsPanel(this->m_me);                       // 刷新手牌布局（“跳牌”）

            if (this->m_bgm)                                               // 防御式判空
            {
                this->m_bgm->selectCardMusic();                           // 选牌音效
            }

            return true;                                                  // 事件已消费
        }
        case QEvent::MouseMove:
        {
            auto* me = static_cast<QMouseEvent*>(event);                  // 转鼠标事件
            if ((me->buttons() & Qt::LeftButton) == 0)                    // 没按住左键
            {
                break;                                                    // 忽略
            }

            // 在主窗口坐标系中取得鼠标位置
            QPoint local = this->mapFromGlobal(me->globalPosition().toPoint()); // 全局转本地
            auto* over = qobject_cast<CardPanel*>(this->childAt(local));  // 鼠标下方子控件

            // 满足条件：开始进入拖选模式
            if (!this->m_dragActive && over != nullptr && over != this->m_curSelCard)
            {
                this->m_dragActive = true;                                // 激活拖选
            }

            if (this->m_dragActive)
            {
                if (over == nullptr)                                      // 不在牌上
                {
                    break;                                                // 不处理
                }

                // 仍然只允许本人牌
                if (over->getOwner() != this->m_me)
                {
                    return QMainWindow::eventFilter(obj, event);          // 交给默认
                }

                // 拖到新牌：切换其选中状态
                if (over != this->m_curSelCard)
                {
                    this->m_curSelCard = over;                            // 更新当前牌
                    this->m_dragTargetSelected = !over->isSelected();     // 目标状态
                    over->setSelected(this->m_dragTargetSelected);        // 切换

                    if (this->m_dragTargetSelected)
                    {
                        this->m_selectedCardSet.insert(over);            // 加入
                    }
                    else
                    {
                        this->m_selectedCardSet.remove(over);            // 移出
                    }

                    this->updateHandCardsPanel(this->m_me);               // 刷新

                    if (this->m_bgm)
                    {
                        this->m_bgm->selectCardMusic();                   // 拖选音效
                    }
                }
            }

            return true;                                                  // 事件已消费
        }
        case QEvent::MouseButtonRelease:
        {
            auto* me = static_cast<QMouseEvent*>(event);                  // 转鼠标事件
            if (me->button() != Qt::LeftButton)                           // 只处理左键
            {
                break;                                                    // 忽略
            }

            this->m_dragActive = false;                                   // 结束拖选
            this->m_curSelCard = nullptr;                                 // 清空当前牌
            return true;                                                  // 事件已消费
        }
        default:
            break;
        }

        return QMainWindow::eventFilter(obj, event);                      // 交给默认
    }

    // -------------------- 情况 2：事件来自主窗口（牌外拖入牌内） --------------------
    if (isMainWindow)
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        {
            auto* me = static_cast<QMouseEvent*>(event);                  // 转鼠标事件
            if (me->button() != Qt::LeftButton)                           // 只处理左键
            {
                break;
            }

            // 牌外按下：只重置拖选状态，不改变任何牌
            this->m_dragActive = false;                                   // 未激活
            this->m_curSelCard = nullptr;                                 // 没有当前牌
            break;
        }
        case QEvent::MouseMove:
        {
            auto* me = static_cast<QMouseEvent*>(event);                  // 转鼠标事件
            if ((me->buttons() & Qt::LeftButton) == 0)                    // 没按住左键
            {
                break;
            }

            QPoint local = this->mapFromGlobal(me->globalPosition().toPoint()); // 全局转本地
            auto* over = qobject_cast<CardPanel*>(this->childAt(local));  // 鼠标下方控件

            // 从牌外拖入牌内：第一次命中牌时进入拖选
            if (!this->m_dragActive && over != nullptr)
            {
                // 只允许本人牌
                if (over->getOwner() != this->m_me)
                {
                    break;
                }

                this->m_dragActive = true;                                // 激活拖选
                this->m_curSelCard = over;                                // 记录当前牌

                this->m_dragTargetSelected = !over->isSelected();         // 目标状态
                over->setSelected(this->m_dragTargetSelected);            // 切换

                if (this->m_dragTargetSelected)
                {
                    this->m_selectedCardSet.insert(over);                // 加入
                }
                else
                {
                    this->m_selectedCardSet.remove(over);                // 移出
                }

                this->updateHandCardsPanel(this->m_me);                   // 刷新

                if (this->m_bgm)
                {
                    this->m_bgm->selectCardMusic();                       // 音效
                }

                return true;
            }

            if (this->m_dragActive && over != nullptr && over != this->m_curSelCard)
            {
                // 拖选过程中换到另一张牌
                if (over->getOwner() != this->m_me)
                {
                    break;
                }

                this->m_curSelCard = over;                                // 更新
                this->m_dragTargetSelected = !over->isSelected();         // 目标
                over->setSelected(this->m_dragTargetSelected);            // 切换

                if (this->m_dragTargetSelected)
                {
                    this->m_selectedCardSet.insert(over);                // 加入
                }
                else
                {
                    this->m_selectedCardSet.remove(over);                // 移出
                }

                this->updateHandCardsPanel(this->m_me);                   // 刷新

                if (this->m_bgm)
                {
                    this->m_bgm->selectCardMusic();                       // 音效
                }

                return true;
            }

            break;
        }
        case QEvent::MouseButtonRelease:
        {
            auto* me = static_cast<QMouseEvent*>(event);                  // 转鼠标事件
            if (me->button() != Qt::LeftButton)
            {
                break;
            }

            this->m_dragActive = false;                                   // 结束拖选
            this->m_curSelCard = nullptr;                                 // 清空
            break;
        }
        default:
            break;
        }
    }

    return QMainWindow::eventFilter(obj, event);                          // 默认处理
}

