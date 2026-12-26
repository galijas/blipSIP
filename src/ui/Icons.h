#pragma once
#include <QColor>
#include <QIcon>

enum class Icon { Gear, Plus, ThreePlus, SinglePhone, ManyPhones, Mic, MicOff, Speaker, SpeakerOff, Call, HangUp, Close, Backspace };

QIcon icon(Icon which, const QColor &color);
QIcon appIcon();
