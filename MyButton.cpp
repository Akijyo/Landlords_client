#include "MyButton.h"

#include <QFont>                                                          // 字体（绘制按钮文字）

MyButton::MyButton(QWidget *parent)
	: QPushButton(parent)
{}

MyButton::~MyButton()
{}

void MyButton::setImages(QString normalImage, QString pressImage, QString hoverImage)
{
	this->m_normalImage = normalImage;
	this->m_pressImage = pressImage;
	this->m_hoverImage = hoverImage;
	this->m_pixmap.load(this->m_normalImage);
	this->update();
}

void MyButton::enterEvent(QEnterEvent* event)
{
	this->m_pixmap.load(this->m_hoverImage);
	this->update();
	QPushButton::enterEvent(event);
}

void MyButton::leaveEvent(QEvent* event)
{
	this->m_pixmap.load(this->m_normalImage);
	this->update();
	QPushButton::leaveEvent(event);
}

void MyButton::mousePressEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton)
	{
		this->m_pixmap.load(this->m_pressImage);
		this->update();
	}
	QPushButton::mousePressEvent(event);
}

void MyButton::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton)
	{
		this->m_pixmap.load(this->m_normalImage);
		this->update();
	}
	QPushButton::mouseReleaseEvent(event);
}

void MyButton::paintEvent(QPaintEvent* event)
{
	Q_UNUSED(event);                                                        // 未使用参数（避免警告）
	QPainter painter(this);                                                 // 画笔
	painter.drawPixmap(this->rect(), this->m_pixmap);                       // 先画按钮三态图片

	// ====================================================================
	// ✅ 联机版增强：允许在图片按钮上叠加文字
	//  - 单机版按钮通常不设置 text，因此不会受到影响
	//  - 联机版新增“取消匹配/准备”等按钮资源缺失时，可直接 setText() 解决
	// ====================================================================
	if (!this->text().isEmpty())                                            // 若按钮存在文字
	{
		QFont f = this->font();                                               // 获取当前字体
		f.setBold(true);                                                      // 加粗（更像 UI 按钮字）
		painter.setFont(f);                                                   // 设置字体
		painter.setPen(Qt::black);                                            // 白色文字
		painter.drawText(this->rect(), Qt::AlignCenter, this->text());        // 居中绘制文字
	}
}

