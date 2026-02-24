#include "ButtonGroup.h"                                                 // 本类头

#include <QDebug>                                                          // 调试

ButtonGroup::ButtonGroup(QWidget* parent)
    : QWidget(parent)
{
    ui.setupUi(this);                                                      // 构建 UI
}

ButtonGroup::~ButtonGroup() = default;

// ========================================================================
// 初始化所有按钮：设置图片、大小，并绑定 clicked -> 对外信号
// ========================================================================
void ButtonGroup::initButton()
{
    // ======================== 1) 开始页按钮 ========================
    // 复用单机版“开始游戏”按钮图片，用于“开始匹配”。
    ui.starGameButton->setImages(":/Button/images/match_1.png",
                                 ":/Button/images/match_2.png",
                                 ":/Button/images/match_3.png");

    ui.starGameButton->setText("");                                       // 单机素材自带文字，必须清空，避免 MyButton 叠字

    // ======================== 2) 联机新增：准备按钮 ========================
    // 准备图片
    ui.readyButton->setImages(":/Button/images/readybutton_1.png",
                              ":/Button/images/readybutton_2.png",
                              ":/Button/images/readybutton_3.png"); 

    // ======================== 3) 出牌按钮（与单机一致） ========================
    ui.onlyPlayCardsButton->setImages(":/Button/images/chupai_btn-1.png",
                                      ":/Button/images/chupai_btn-2.png",
                                      ":/Button/images/chupai_btn-3.png");
    ui.onlyPlayCardsButton->setText("");                                  // 清空默认文字

    ui.playCardsButton->setImages(":/Button/images/chupai_btn-1.png",
                                  ":/Button/images/chupai_btn-2.png",
                                  ":/Button/images/chupai_btn-3.png");
    ui.playCardsButton->setText("");                                      // 清空默认文字

    ui.refuseCardsButton->setImages(":/Button/images/pass_btn-1.png",
                                    ":/Button/images/pass_btn-2.png",
                                    ":/Button/images/pass_btn-3.png");
    ui.refuseCardsButton->setText("");                                    // 清空默认文字

    // ======================== 4) 抢地主按钮（与单机一致） ========================
    ui.refuseLordButton->setImages(":/Button/images/buqiang-1.png",
                                   ":/Button/images/buqiang-2.png",
                                   ":/Button/images/buqiang-3.png");
    ui.refuseLordButton->setText("");                                     // 清空默认文字

    ui.oneScoreLordButton->setImages(":/Button/images/1fen-1.png",
                                     ":/Button/images/1fen-2.png",
                                     ":/Button/images/1fen-3.png");
    ui.oneScoreLordButton->setText("");                                   // 清空默认文字

    ui.twoScoreLordButton->setImages(":/Button/images/2fen-1.png",
                                     ":/Button/images/2fen-2.png",
                                     ":/Button/images/2fen-3.png");
    ui.twoScoreLordButton->setText("");                                   // 清空默认文字

    ui.threeScoreLordButton->setImages(":/Button/images/3fen-1.png",
                                       ":/Button/images/3fen-2.png",
                                       ":/Button/images/3fen-3.png");
    ui.threeScoreLordButton->setText("");                                 // 清空默认文字

    // ======================== 5) 统一设置按钮大小 ========================
    // 单机版按钮固定 90x45，我们保持一致，确保 UI 对齐。
    const QVector<MyButton*> allButtons =
    {
        ui.starGameButton,
        ui.readyButton,
        ui.onlyPlayCardsButton,
        ui.playCardsButton,
        ui.refuseCardsButton,
        ui.refuseLordButton,
        ui.oneScoreLordButton,
        ui.twoScoreLordButton,
        ui.threeScoreLordButton
    };

    for (MyButton* b : allButtons)
    {
        if (!b)
        {
            continue;
        }
        b->setFixedSize(90, 45);                                           // 固定大小（对齐单机）
    }

    // ======================== 6) clicked -> 对外信号 ========================

    // “开始匹配/取消匹配”使用同一个按钮：根据 matchMode 决定发哪个信号
    connect(ui.starGameButton, &MyButton::clicked, this, [this]()
    {
        if (m_matching)
        {
            emit sigCancelMatch();                                         // 正在匹配 -> 取消
        }
        else
        {
            emit sigStartMatch();                                          // 未匹配 -> 开始
        }
    });

    // 准备
    connect(ui.readyButton, &MyButton::clicked, this, &ButtonGroup::sigReady);

    // 出牌
    connect(ui.onlyPlayCardsButton, &MyButton::clicked, this, &ButtonGroup::sigPlayCards);
    connect(ui.playCardsButton, &MyButton::clicked, this, &ButtonGroup::sigPlayCards);
    connect(ui.refuseCardsButton, &MyButton::clicked, this, &ButtonGroup::sigRefuseCards);

    // 抢地主（0/1/2/3），附带 firstCall 标记
    connect(ui.refuseLordButton, &MyButton::clicked, this, [this]() { emit sigGrabLord(0, m_firstCall); });
    connect(ui.oneScoreLordButton, &MyButton::clicked, this, [this]() { emit sigGrabLord(1, m_firstCall); });
    connect(ui.twoScoreLordButton, &MyButton::clicked, this, [this]() { emit sigGrabLord(2, m_firstCall); });
    connect(ui.threeScoreLordButton, &MyButton::clicked, this, [this]() { emit sigGrabLord(3, m_firstCall); });

    // 初始状态：未匹配
    setMatchMode(false);                                                   // 默认显示“开始匹配”
}

// ========================================================================
// 页面切换
// ========================================================================
void ButtonGroup::setCurrentPage(PageIndex index)
{
    ui.stackedWidget->setCurrentIndex(static_cast<int>(index));            // 切页
}

ButtonGroup::PageIndex ButtonGroup::getCurrentPage() const
{
    return static_cast<PageIndex>(ui.stackedWidget->currentIndex());       // 返回当前页
}

// ========================================================================
// matchMode：开始页显示“开始匹配” or “取消匹配”
// 说明：
//  - 我们复用同一个按钮控件，只在“匹配中”状态下切换图片与文字。
//  - 这样可以保证按钮位置与单机版完全一致（仍然居中）。
// ========================================================================
void ButtonGroup::setMatchMode(bool matching)
{
    m_matching = matching;                                                 // 保存状态

    if (!m_matching)
    {
        // 未匹配：显示单机版 start 图片（图片内自带“开始游戏”字样）
        ui.starGameButton->setImages(":/Button/images/match_1.png",
                                     ":/Button/images/match_2.png",
                                     ":/Button/images/match_3.png");
        ui.starGameButton->setText("");                                   // 清空叠字
    }
    else
    {
        // 匹配中：使用通用按钮背景 + 文字“取消匹配”
        ui.starGameButton->setImages(":/Button/images/cancelmatch_1.png",
                                     ":/Button/images/cancelmatch_2.png",
                                     ":/Button/images/cancelmatch_3.png");
        ui.starGameButton->setText("");                                   //清空叠字
    }

    ui.starGameButton->update();                                           // 立即刷新
}

// ========================================================================
// setCurrentBet：按当前最高叫分 bestBet 隐藏部分按钮
// 例如：
//  - bestBet=0：显示 1/2/3
//  - bestBet=1：隐藏 1
//  - bestBet=2：隐藏 1/2
// ========================================================================
void ButtonGroup::setCurrentBet(int bestBet, bool firstCall)
{
    m_firstCall = firstCall;                                               // 记录“叫/抢”语音选择

    // 0 分按钮（不叫/不抢）永远显示
    ui.refuseLordButton->setVisible(true);

    // 默认全部显示
    ui.oneScoreLordButton->setVisible(true);
    ui.twoScoreLordButton->setVisible(true);
    ui.threeScoreLordButton->setVisible(true);

    // 按 bestBet 隐藏
    if (bestBet >= 1)
    {
        ui.oneScoreLordButton->setVisible(false);
    }
    if (bestBet >= 2)
    {
        ui.twoScoreLordButton->setVisible(false);
    }
    // bestBet==3 时理论不会再进入叫分页（服务器会直接结束 bidding），这里保持 3 分按钮显示即可。
}
