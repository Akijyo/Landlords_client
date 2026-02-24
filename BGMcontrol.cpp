#include "BGMcontrol.h"

BGMcontrol::BGMcontrol(QObject *parent=nullptr)
	: QObject(parent)
{
	for (int i = 0;i < 5;i++)
	{
		QMediaPlayer* player = new QMediaPlayer(this);
		MediaPlaylist* playlist = new MediaPlaylist(this);
		//对顺序播放和循环播放进行设置
		if (i < 2 || i == 4)
		{
			playlist->setPlaybackMode(PlaybackMode::CurrentItemOnce);
		}
		else if (i == 2)
		{
			playlist->setPlaybackMode(PlaybackMode::Loop);
		}
		//绑定音频输出
		QAudioOutput *audio = new QAudioOutput(this);
		player->setAudioOutput(audio);
		//绑定播放列表
		playlist->setPlayer(player);
		this->m_player.push_back(player);
		this->m_playlist.push_back(playlist);
	}
	this->initBGM();
}

BGMcontrol::~BGMcontrol()
{}

void BGMcontrol::startBGM(int volume)
{
	this->m_playlist[2]->setCurrentIndex(0);
	this->m_player[2]->audioOutput()->setVolume(volume / 100.0);
	this->m_player[2]->play();
}

void BGMcontrol::stopBGM()
{
	this->m_player[2]->stop();
}

void BGMcontrol::playerRobLordMusic(int point, bool isFirst, Player::Gender sex)
{
	//根据性别取播放器索引
	int index = (int)sex;
	if (isFirst && point)//叫地主提示音
	{
		this->m_playlist[index]->setCurrentIndex(Order);
	}
	else if (point == 0)//不抢/不叫
	{
		if (isFirst)
		{
			this->m_playlist[index]->setCurrentIndex(NoOrder);
		}
		else
		{
			this->m_playlist[index]->setCurrentIndex(NoRob);
		}
	}
	else if (point==2)
	{
		this->m_playlist[index]->setCurrentIndex(Rob1);
	}
	else if (point == 3)
	{
		this->m_playlist[index]->setCurrentIndex(Rob2);
	}
	this->m_player[index]->audioOutput()->setVolume(1.0);
	this->m_player[index]->play();
}

void BGMcontrol::playCardMusic(Cards cards, bool isFirst, Player::Gender sex)
{
	int index = (int)sex;
	//引入playhand类分析牌型
	PlayHand ph(cards);
	PlayHand::HandType type = ph.getType();
	//取出牌的点数
	Card::CardPoint pt = cards.takeRandomCard().getPoint();
	//记录列表位置
	int number = 0;
	switch (type)
	{
	case PlayHand::Hand_Single:
		number = pt - 1;
		break;
	case PlayHand::Hand_Pair:
		number = pt - 1 + 15;
		break;
	case PlayHand::Hand_Triple:
		number = pt - 1 + 15 + 13;
		break;
	case PlayHand::Hand_Triple_Single:
		number = ThreeBindOne;
		break;
	case PlayHand::Hand_Triple_Pair:
		number = ThreeBindPair;
		break;
	case PlayHand::Hand_Plane:
	case PlayHand::Hand_Plane_With_Singles:
	case PlayHand::Hand_Plane_With_Pairs:
		number = Plane;
		break;
	case PlayHand::Hand_Seq_Pair:
		number = SequencePair;
		break;
	case PlayHand::Hand_Seq_Single:
		number = Sequence;
		break;
	case PlayHand::Hand_Four_Two_Singles:
		number = FourBindTwo;
		break;
	case PlayHand::Hand_Four_Two_Pairs:
		number = FourBind2Pair;
		break;
	case PlayHand::Hand_Bomb:
		number = Bomb;
		break;
	case PlayHand::Hand_Bomb_Jokers:
		number = JokerBomb;
		break;
	default:
		break;
	}
	//如果非首发且在特别牌型范围内，则选择“大你”音效
	if (!isFirst && number >= Plane && number <= FourBind2Pair)
	{
		this->m_playlist[index]->setCurrentIndex(MoreBiger1 + QRandomGenerator::global()->bounded(2));
	}
	else
	{
		this->m_playlist[index]->setCurrentIndex(number);
	}
	this->m_player[index]->audioOutput()->setVolume(1.0);
	this->m_player[index]->play();
	//播放牌型动画（特效音非角色音）炸弹和飞机
	switch (number)
	{
	case Bomb:
	case JokerBomb:
		this->bombMusic();
		break;
	case Plane:
		this->planeMusic();
		break;
	default:
		break;
	}
}

void BGMcontrol::passMusic(Player::Gender sex)
{
	int index = (int)sex;
	this->m_playlist[index]->setCurrentIndex(Pass1 + QRandomGenerator::global()->bounded(4));
	this->m_player[index]->audioOutput()->setVolume(1.0);
	this->m_player[index]->play();
}

void BGMcontrol::dispatchMusic()
{
	//发牌音乐循环播放形成发牌背景音
	this->m_playlist[3]->setPlaybackMode(PlaybackMode::CurrentItemInLoop);
	this->m_playlist[3]->setCurrentIndex(Dispatch);
	this->m_player[3]->audioOutput()->setVolume(1.0);
	this->m_player[3]->play();
}

void BGMcontrol::startDispatchMusic()
{
	// 兼容联机版新命名（内部仍复用原循环发牌音）
	this->dispatchMusic();
}

void BGMcontrol::stopDispatchMusic()
{
	//停止发牌音乐
	this->m_player[3]->stop();
}

void BGMcontrol::selectCardMusic()
{
	this->m_playlist[3]->setPlaybackMode(PlaybackMode::CurrentItemOnce);
	this->m_playlist[3]->setCurrentIndex(SelectCard);
	this->m_player[3]->audioOutput()->setVolume(1.0);
	this->m_player[3]->play();
}

void BGMcontrol::planeMusic()
{
	this->m_playlist[3]->setPlaybackMode(PlaybackMode::CurrentItemOnce);
	this->m_playlist[3]->setCurrentIndex(PlaneVoice);
	this->m_player[3]->audioOutput()->setVolume(1.0);
	this->m_player[3]->play();
}

void BGMcontrol::bombMusic()
{
	this->m_playlist[3]->setPlaybackMode(PlaybackMode::CurrentItemOnce);
	this->m_playlist[3]->setCurrentIndex(BombVoice);
	this->m_player[3]->audioOutput()->setVolume(1.0);
	this->m_player[3]->play();
}

void BGMcontrol::alertMusic()
{
	this->m_playlist[3]->setPlaybackMode(PlaybackMode::CurrentItemOnce);
	this->m_playlist[3]->setCurrentIndex(Alert);
	this->m_player[3]->audioOutput()->setVolume(1.0);
	this->m_player[3]->play();
}

void BGMcontrol::endMusic(bool isWin)
{
	if (isWin)
	{
		this->m_playlist[4]->setCurrentIndex(0);
	}
	else
	{
		this->m_playlist[4]->setCurrentIndex(1);
	}
	this->m_player[4]->audioOutput()->setVolume(1.0);
	this->m_player[4]->play();
}

void BGMcontrol::lastHandMusic(CardType type, Player::Gender sex)
{
	int index = (int)sex;
	//如果当前播放器已经停止，则设置提示音并播放
	if (this->m_player[index]->playbackState() == QMediaPlayer::StoppedState)
	{
		this->m_playlist[index]->setCurrentIndex(type);
		this->m_player[index]->audioOutput()->setVolume(1.0);
		this->m_player[index]->play();
	}
	else//如果仍在播放，则1.5s后再提示
	{
		QTimer::singleShot(1500, this, [=]()
			{
				this->m_playlist[index]->setCurrentIndex(type);
				this->m_player[index]->audioOutput()->setVolume(1.0);
				this->m_player[index]->play();
			});
	}
}

void BGMcontrol::initBGM()
{
	//读json配置文件
	QFile file(":/Json/conf/playList.json");
	if (!file.open(QIODevice::ReadOnly))
	{
		qWarning("Couldn't open playList.json file.");
		return;
	}
	QByteArray data = file.readAll();
	file.close();
	//解析json
	QJsonDocument doc = QJsonDocument::fromJson(data);
	QJsonObject obj = doc.object();
	//设置播放列表
	QStringList list;
	list << "Man" << "Woman" << "BGM" << "Other" << "Ending";
	for (int i = 0;i < list.size();i++)
	{
		QString prefix = list[i];
		QJsonArray jarray = obj.value(prefix).toArray();
		for (auto jvalue : jarray)
		{
			QString path = jvalue.toString();
			this->m_playlist[i]->addMedia(QUrl(path));
		}
	}
}

