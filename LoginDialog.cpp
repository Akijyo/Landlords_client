#include "LoginDialog.h"                                                   // 头文件

#include <QVBoxLayout>                                                      // 垂直布局
#include <QHBoxLayout>                                                      // 水平布局
#include <QFormLayout>                                                      // 表单布局
#include <QJsonDocument>                                                    // JSON 文档
#include <QJsonObject>                                                      // JSON 对象
#include <QUrl>                                                             // URL
#include <QNetworkRequest>                                                  // HTTP 请求

LoginDialog::LoginDialog(QWidget* parent)
    : QDialog(parent)
    , m_hostEdit(new QLineEdit(this))
    , m_portSpin(new QSpinBox(this))
    , m_userEdit(new QLineEdit(this))
    , m_passEdit(new QLineEdit(this))
    , m_statusLabel(new QLabel(this))
    , m_loginBtn(new QPushButton(this))
    , m_registerBtn(new QPushButton(this))
{
    // ======================== 窗口属性 ========================
    setWindowTitle("斗地主联机 - 登录");                                    // 标题
    setModal(true);                                                         // 模态对话框
    setFixedSize(420, 260);                                                 // 固定大小

    // ======================== 输入控件默认值 ========================
    m_hostEdit->setText("127.0.0.1");                                      // 默认本机
    m_portSpin->setRange(1, 65535);                                          // 端口范围
    m_portSpin->setValue(8080);                                              // 默认 8080（与 server.json 常见一致）

    m_userEdit->setPlaceholderText("用户名");                               // 占位提示
    m_passEdit->setPlaceholderText("密码");                                // 占位提示
    m_passEdit->setEchoMode(QLineEdit::Password);                            // 密码掩码

    m_loginBtn->setText("登录");                                           // 按钮文本
    m_registerBtn->setText("注册");                                        // 按钮文本

    m_statusLabel->setText("请输入服务器地址、账号密码");                    // 初始提示
    m_statusLabel->setWordWrap(true);                                        // 自动换行

    // ======================== 布局 ========================
    QVBoxLayout* root = new QVBoxLayout(this);                               // 根布局

    QFormLayout* form = new QFormLayout();                                   // 表单布局
    form->addRow("服务器 Host:", m_hostEdit);                               // Host 行
    form->addRow("服务器 Port:", m_portSpin);                              // Port 行
    form->addRow("用户名:", m_userEdit);                                    // 用户名
    form->addRow("密码:", m_passEdit);                                     // 密码

    root->addLayout(form);                                                   // 加到根布局
    root->addWidget(m_statusLabel);                                          // 状态提示

    QHBoxLayout* btnRow = new QHBoxLayout();                                 // 按钮行
    btnRow->addStretch(1);                                                   // 左侧弹簧
    btnRow->addWidget(m_registerBtn);                                        // 注册
    btnRow->addWidget(m_loginBtn);                                           // 登录
    root->addLayout(btnRow);                                                 // 加到根布局

    // ======================== 信号槽 ========================
    connect(m_registerBtn, &QPushButton::clicked, this, &LoginDialog::doRegister); // 注册
    connect(m_loginBtn,    &QPushButton::clicked, this, &LoginDialog::doLogin);    // 登录
}

QString LoginDialog::makeHttpUrl(const QString& path) const
{
    const QString host = m_hostEdit->text().trimmed();                       // host
    const int port = m_portSpin->value();                                    // port
    return QString("http://%1:%2%3").arg(host).arg(port).arg(path);        // 拼接 URL
}

void LoginDialog::doRegister()
{
    m_statusLabel->setText("正在注册...");                                  // 提示

    // 组装 JSON
    QJsonObject body;                                                        // JSON body
    body["username"] = m_userEdit->text().trimmed();                       // 用户名
    body["password"] = m_passEdit->text();                                 // 密码

    // 构造请求
    QNetworkRequest req(QUrl(makeHttpUrl("/api/register")));               // URL
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); // JSON

    // 发送 POST
    QNetworkReply* reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    // 回包处理
    connect(reply, &QNetworkReply::finished, this, [this, reply]()
    {
        handleReply(reply, "register");                                    // 统一处理
    });
}

void LoginDialog::doLogin()
{
    m_statusLabel->setText("正在登录...");                                  // 提示

    // 组装 JSON
    QJsonObject body;                                                        // JSON body
    body["username"] = m_userEdit->text().trimmed();                       // 用户名
    body["password"] = m_passEdit->text();                                 // 密码

    // 构造请求
    QNetworkRequest req(QUrl(makeHttpUrl("/api/login")));                  // URL
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); // JSON

    // 发送 POST
    QNetworkReply* reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    // 回包处理
    connect(reply, &QNetworkReply::finished, this, [this, reply]()
    {
        handleReply(reply, "login");                                       // 统一处理
    });
}

void LoginDialog::handleReply(QNetworkReply* reply, const QString& opName)
{
    // 读取 HTTP 状态
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    // 读取 body
    const QByteArray raw = reply->readAll();                                 // 原始数据
    reply->deleteLater();                                                    // 释放

    // 解析 JSON
    QJsonParseError err;                                                     // 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);            // 解析
    if (err.error != QJsonParseError::NoError || !doc.isObject())            // 非法 JSON
    {
        m_statusLabel->setText(QString("%1 响应不是合法 JSON（HTTP %2）：%3")
                               .arg(opName)
                               .arg(httpStatus)
                               .arg(err.errorString()));
        return;
    }

    const QJsonObject obj = doc.object();                                    // 取对象
    const bool ok = obj.value("ok").toBool();                               // ok
    const QString msg = obj.value("msg").toString();                        // msg

    if (!ok)                                                                 // 失败
    {
        m_statusLabel->setText(QString("%1 失败（HTTP %2）：%3").arg(opName).arg(httpStatus).arg(msg));
        return;
    }

    // register 成功只提示
    if (opName == "register")                                               // 注册
    {
        m_statusLabel->setText("注册成功，请点击登录");                     // 提示
        return;
    }

    // login 成功：提取 token / user_id
    const QString token = obj.value("token").toString();                   // token
    const qint64 userId = static_cast<qint64>(obj.value("user_id").toDouble()); // user_id

    m_statusLabel->setText("登录成功，正在进入游戏...");                     // 提示

    emit sigLoginSuccess(m_hostEdit->text().trimmed(),                       // host
                         m_portSpin->value(),                                // port
                         m_userEdit->text().trimmed(),                       // username
                         token,                                              // token
                         userId);                                            // userId

    accept();                                                                // 关闭对话框（Accepted）
}
