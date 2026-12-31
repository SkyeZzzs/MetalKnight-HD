#pragma once
void snd_init(void);
void snd_stop(void);
void snd_pause(int p);
struct Film;
void snd_film(struct Film *f);  // 开始播放影片的声音，NULL = 停止
void snd_film_pump(struct Film *f);
void film_play(const char *name);
