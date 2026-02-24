#pragma once

#include <QDialog>                       // 登录对话框基类
#include <QNetworkAccessManager>         // HTTP 网络访问
#include <QNetworkReply>                 // HTTP 响应
#include <QLineEdit>                     // 文本输入框
#include <QSpinBox>                      // 端口输入
#include <QLabel>                        // 文本提示
#include <QPushButton>                   // 按钮

/*
 * LoginDialog
 * -----------
 * 负责：
 *  1) 调用服务端 HTTP 接口 /api/register /api/login
 *  2) 获取 token + user_id
 *  3) 返回给主窗口（GamePannel）去建立 WebSocket 连接
 */
class LoginDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit LoginDialog(QWidget* parent = nullptr);                        // 构造

signals:
    void sigLoginSuccess(const QString& host,
                         int port,
                         const QString& username,
                         const QString& token,
                         qint64 userId);                                   // 登录成功

private:
    // 组装 URL（HTTP）
    QString makeHttpUrl(const QString& path) const;                         // 拼接 http://host:port/path

    // 发送 register/login 请求
    void doRegister();                                                      // 注册
    void doLogin();                                                         // 登录

    // 处理 HTTP 返回
    void handleReply(QNetworkReply* reply, const QString& opName);          // 统一处理

private:
    // ======================== UI 控件 ========================
    QLineEdit* m_hostEdit;                                                  // 服务器地址
    QSpinBox*  m_portSpin;                                                  // 服务器端口
    QLineEdit* m_userEdit;                                                  // 用户名
    QLineEdit* m_passEdit;                                                  // 密码
    QLabel*    m_statusLabel;                                               // 状态提示
    QPushButton* m_loginBtn;                                                // 登录按钮
    QPushButton* m_registerBtn;                                             // 注册按钮

    // ======================== 网络 ========================
    QNetworkAccessManager m_nam;                                            // HTTP 管理器
};
