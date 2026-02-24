#pragma once

#include <QObject>
#include<qmediaplayer.h>
#include<MediaPlaylist.h>
#include<qaudiooutput.h>
#include<qfile.h>
#include<qjsondocument.h>
#include<qjsonarray.h>
#include<qjsonobject.h>
#include<qjsonvalue.h>
#include<Player.h>
#include "Cards.h"
#include"PlayHand.h"
#include<qtimer.h>

class BGMcontrol  : public QObject
{
	Q_OBJECT

public:
    enum CardType
    {
        // 单张牌
        Three,
        Foue,
        Five,
        Six,
        Seven,
        Eight,
        Nine,
        Ten,
        Jack,
        Queen,
        King,
        Ace,
        Tow,
        SmallJoker,
        BigJoker,
        // 两张牌
        Three_Double,
        Foue_Double,
        Five_Double,
        Six_Double,
        Seven_Double,
        Eight_Double,
        Nine_Double,
        Ten_Double,
        Jack_Double,
        Queen_Double,
        King_Double,
        Ace_Double,
        Tow_Double,
        // 三张牌
        Three_Triple,
        Foue_Triple,
        Five_Triple,
        Six_Triple,
        Seven_Triple,
        Eight_Triple,
        Nine_Triple,
        Ten_Triple,
        Jack_Triple,
        Queen_Triple,
        King_Triple,
        Ace_Triple,
        Tow_Triple,
        // 其他组合
        Plane,          // 飞机
        SequencePair,   // 连对
        ThreeBindOne,   // 三带一
        ThreeBindPair,  // 三带一对
        Sequence,       // 顺子
        FourBindTwo,    // 四带二(单张)
        FourBind2Pair,  // 四带两对
        Bomb,           // 炸弹
        JokerBomb,      // 王炸
        Pass1,          // 过
        Pass2,
        Pass3,
        Pass4,
        MoreBiger1,     // 大你
        MoreBiger2,
        Biggest,        // 压死
        // 抢地主
        NoOrder,        // 不叫
        NoRob,          // 不抢
        Order,          // 叫地主
        Rob1,           // 抢地主
        Rob2,
        Last1,          // 只剩1张牌
        Last2           // 只剩2张牌
    };

    enum AssistMusic
    {
        Dispatch,   // 发牌
        SelectCard, // 选牌
        PlaneVoice, // 飞机
        BombVoice,  // 炸弹
        Alert,      // 提醒
    };

	BGMcontrol(QObject *parent);
	~BGMcontrol();
	//1.开始播放背景音乐
    void startBGM(int volume=100);
	//2.停止播放背景音乐
	void stopBGM();
	//3.播放玩家抢地主音乐
    void playerRobLordMusic(int point, bool isFirst, Player::Gender sex);
	//4.播放玩家出牌音乐
    void playCardMusic(Cards cards, bool isFirst, Player::Gender sex);
	//5.播放玩家不出牌音乐
    void passMusic(Player::Gender sex);
	//6.播放发牌音乐
	void dispatchMusic();
	//6.1 联机版：播放发牌背景音（兼容旧调用名）
	void startDispatchMusic();
	//6.2 联机版：单次发牌音（每发到一张牌触发一次）
	void dispatchOnceMusic();
    // 7.停止发牌音乐
    void stopDispatchMusic();
	// 8.播放选牌音乐
	void selectCardMusic();
    // 9.播放飞机音乐
	void planeMusic();
    // 10.播放炸弹音乐
	void bombMusic();
    // 11.播放提醒音乐
	void alertMusic();
	//12.播放结尾音乐
    void endMusic(bool isWin);
    //13.最后手牌提示音
    void lastHandMusic(CardType type, Player::Gender sex);
private:
	//0-man 1-woman 2-bgm 3-特效音 4-结束音
	//0,1,4都是单次播放，2是循环播放，3是都有可能
	QVector<QMediaPlayer*> m_player;
	QVector<MediaPlaylist*> m_playlist;
	void initBGM();//初始化背景音乐播放器
};

