#pragma once

#include <QWidget>                                                         // QWidget 基类
#include <QVector>                                                         // Qt 容器

#include "ui_ButtonGroup.h"                                              // uic 生成的 UI 头
#include "MyButton.h"                                                    // 自定义图片按钮

/*
 * ButtonGroup
 * ----------
 * “按钮组”控件：负责在不同游戏阶段展示不同按钮。
 *
 * ✅ 单机版：开始游戏 / 叫抢地主 / 出牌 / 只出牌 / 空
 * ✅ 联机版：在单机版基础上新增“准备页”，并把开始页改为“开始匹配/取消匹配”两种模式。
 *
 * 设计原则：
 *  - UI 尽量与单机版保持一致（仍然用 stackedWidget 切页）。
 *  - 新增按钮优先复用既有素材，不强行新增图片文件。
 *  - 信号只描述“用户点击了什么”，不直接耦合网络协议。
 */
class ButtonGroup : public QWidget
{
    Q_OBJECT

public:
    // stackedWidget 中的页面索引（注意：与 ButtonGroup.ui 的页面顺序严格对应）
    enum PageIndex
    {
        StartGamePage = 0,                                                 // 开始匹配/取消匹配（复用单机“开始游戏页”布局）
        ReadyPage     = 1,                                                 // ✅ 联机新增：准备页
        CallAndGrabPage = 2,                                               // 叫/抢地主
        PlayAndRefusePage = 3,                                             // 出牌/不出
        OnlyPlayCardsPage = 4,                                             // 只出牌（先手）
        EmptyPage = 5                                                     // 空页
    };

public:
    explicit ButtonGroup(QWidget* parent = nullptr);
    ~ButtonGroup() override;

    void initButton();                                                     // 初始化所有按钮（图片、大小、连接）

    void setCurrentPage(PageIndex index);                                  // 切换页面
    PageIndex getCurrentPage() const;                                      // 获取当前页面

    // ======================== 联机扩展 ========================
    void setMatchMode(bool matching);                                      // true=显示“取消匹配”；false=显示“开始匹配”
    void setCurrentBet(int bestBet, bool firstCall);                       // 叫/抢地主页面：按当前最高分隐藏部分按钮

signals:
    // ======================== 大厅/房间 ========================
    void sigStartMatch();                                                  // 点击“开始匹配”
    void sigCancelMatch();                                                 // 点击“取消匹配”
    void sigReady();                                                       // 点击“准备”

    // ======================== 游戏过程 ========================
    void sigPlayCards();                                                   // 点击“出牌”
    void sigRefuseCards();                                                 // 点击“不出”

    // bet：0/1/2/3
    // first：true=第一轮叫分（语音使用“叫地主”），false=后续抢分（语音使用“抢地主”）
    void sigGrabLord(int bet, bool first);

private:
    Ui::ButtonGroupClass ui;                                               // UI

    bool m_matching = false;                                               // 当前是否处于“正在匹配”状态
    bool m_firstCall = true;                                               // 当前叫分是否为“第一轮”
};
