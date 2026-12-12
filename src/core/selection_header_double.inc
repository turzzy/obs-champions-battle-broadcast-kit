// Generated from a double-battle recording (tools/selection/make_header_template.py build-double):
// mean "ダブルバトル" title of 157 preview / 対戦準備中 frames from 2 games (own max 3.5, leave-one-game-out max 3.5).
static const double kHeaderTemplateDouble[144] = {
	0.0, 0.0, 0.0, 0.0, 7.4, 0.0, 0.0, 4.3, 1.4, 0.0, 0.0, 0.0, 0.0, 0.1, 0.3, 0.0, 0.0, 0.4, 1.9, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 150.4, 163.3, 188.4, 158.8, 159.4, 211.5, 112.2, 116.1, 0.0, 0.0, 94.0, 139.3, 113.2, 113.0, 0.0, 0.0, 78.1, 129.7, 0.0, 0.0, 0.0, 0.0, 0.0, 63.7, 167.5, 104.0, 81.6, 0.0, 4.8, 120.3, 120.0, 120.2, 83.5, 0.0, 124.6, 123.3, 0.0, 186.1, 96.6, 11.9, 95.6, 128.9, 66.0, 22.3, 0.0, 0.0, 0.0, 0.0, 7.1, 176.5, 8.0, 0.0, 116.0, 35.9, 113.3, 104.2, 131.0, 39.9, 86.1, 107.6, 22.1, 127.5, 48.2, 59.9, 115.4, 127.5, 134.3, 1.5, 0.3, 0.0, 0.0, 0.0, 143.0, 36.2, 0.0, 92.5, 58.8, 0.0, 83.5, 119.7, 39.8, 79.9, 4.1, 15.9, 75.9, 106.5, 0.0, 0.0, 77.4, 103.9, 56.0, 0.0, 1.4, 0.1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.3
};
// Threshold 12.0 as for the single title. A single battle's title is 12.3-12.5 from this template (at a 18 px
// offset, where both "バトル" overlap) while 5.5-8.9 from its own, so battlePicks() takes the nearer template;
// a double battle's title is about 37 from the single template.
static const double kHeaderMaxDistanceDouble = 12.0;
