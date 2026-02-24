#pragma once

#include <QWidget>
#include<qpixmap.h>
#include<qevent.h>
#include<qtimer.h>
#include<qpainter.h>

/*
* 此类为倒计时组件类
* 用户界面显示一个时钟和数字图片，表示剩余时间
* 当轮到玩家出牌时开始计时，时间小于10秒时显示倒计时数字，小于5秒时发出信号提醒警告音，时间到时选择不出
* 5秒提示和时间到信号发送给主窗口GamePanel类处理
*/
class Ticking  : public QWidget
{
	Q_OBJECT

public:
	Ticking(QWidget *parent);
	~Ticking();
	void startTicking(int count=15);
	void stopTicking();
protected:
	void paintEvent(QPaintEvent* event) override;
private:
	//时钟图片
	QPixmap m_clockPixmap;
	//计时/数字图片
	QPixmap m_numberPixmap;
	QTimer* m_timer;
	//总时间/剩余时间
	int m_count;
signals:
	//发送给主窗口GamePanel类，提醒倒计时警告音
	void sigNoMuchTime();
	//发送给主窗口GamePanel类，提醒时间到
	void sigTimeout();
};

