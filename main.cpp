#include <QApplication>                     // Qt 应用

#include "LoginDialog.h"                   // 登录对话框
#include "GamePannel.h"                    // 主窗口

/*
 * main
 * ----
 * 启动流程（联机版）：
 *   1) 弹出 LoginDialog，调用 HTTP /api/login 获取 token
 *   2) 创建 GamePannel，并用 token 建立 WebSocket /ws?token=...
 */
int main(int argc, char* argv[])
{
    QApplication app(argc, argv);           // Qt 应用实例

    LoginDialog login;                      // 登录对话框
    GamePannel* window = nullptr;           // 主窗口指针

    // 登录成功：创建主窗口
    QObject::connect(&login, &LoginDialog::sigLoginSuccess,
                     [&](const QString& host, int port, const QString& username, const QString& token, qint64 userId)
    {
        window = new GamePannel(host, port, username, token, userId);       // 创建主窗口
        window->show();                                                     // 显示
        login.accept();                                                     // 关闭对话框
    });

    // 执行登录对话框（阻塞）
    if (login.exec() != QDialog::Accepted)
    {
        return 0;                                                           // 用户取消
    }

    return app.exec();                                                      // 进入事件循环
}
