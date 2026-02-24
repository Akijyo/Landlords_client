cmake_minimum_required(VERSION 3.16)                                  # Qt6 常用最低版本

project(ddz_client VERSION 1.0 LANGUAGES CXX)                         # 项目名

set(CMAKE_CXX_STANDARD 17)                                            # C++17
set(CMAKE_CXX_STANDARD_REQUIRED ON)                                   # 强制
set(CMAKE_CXX_EXTENSIONS OFF)                                         # 关闭 GNU 扩展

# Qt 自动处理：moc / uic / rcc
set(CMAKE_AUTOMOC ON)                                                 # 自动 moc
set(CMAKE_AUTOUIC ON)                                                 # 自动 uic
set(CMAKE_AUTORCC ON)                                                 # 自动 rcc

# Qt6 组件（联机版需要 WebSockets + Network + Multimedia）
find_package(Qt6 REQUIRED COMPONENTS Widgets Network WebSockets Multimedia)

# 源文件（显式列出，方便你在 VS/QtCreator 里直接看到结构）
set(SRC
    main.cpp

    GamePannel.cpp
    GamePanelInit.cpp
    GamePanelProcess.cpp
    GamePanelUi.cpp
    GamePanelAnim.cpp

    LoginDialog.cpp

    ButtonGroup.cpp
    MyButton.cpp

    Card.cpp
    Cards.cpp
    CardPanel.cpp

    Player.cpp
    UserPlayer.cpp
    RobotPlayer.cpp
    RobotGrabLord.cpp
    RobotPlayCards.cpp

    GameControl.cpp
    PlayHand.cpp
    Strategy.cpp

    Animation.cpp
    BGMcontrol.cpp
    MediaPlaylist.cpp
    Ticking.cpp

    ScorePanel.cpp
    EndingPanel.cpp

    net/DdzClient.cpp
)

set(HDR
    GamePannel.h
    LoginDialog.h

    ButtonGroup.h
    MyButton.h

    Card.h
    Cards.h
    CardPanel.h

    Player.h
    UserPlayer.h
    RobotPlayer.h
    RobotGrabLord.h
    RobotPlayCards.h

    GameControl.h
    PlayHand.h
    Strategy.h

    Animation.h
    BGMcontrol.h
    MediaPlaylist.h
    Ticking.h

    ScorePanel.h
    EndingPanel.h

    net/DdzClient.h
)

set(UI
    GamePannel.ui
    ButtonGroup.ui
    ScorePanel.ui
)

set(RCC
    GamePannel.qrc
)

add_executable(ddz_client
    ${SRC}
    ${HDR}
    ${UI}
    ${RCC}
)

target_include_directories(ddz_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})  # 头文件搜索路径

target_link_libraries(ddz_client
    PRIVATE
        Qt6::Widgets
        Qt6::Network
        Qt6::WebSockets
        Qt6::Multimedia
)

# Windows: 避免控制台窗口（如果你希望有控制台，注释掉即可）
if (WIN32)
    set_target_properties(ddz_client PROPERTIES WIN32_EXECUTABLE ON)
endif()
