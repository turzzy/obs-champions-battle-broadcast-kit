// Generated from the project's own recordings (tools/selection/make_header_template.py): mean
// title of 225 ranked single-battle frames from 45 recordings (leave-one-out max 18.9).
static const double kHeaderTemplate[144] = {
	0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 22.5, 3.0, 0.0, 0.0, 0.0, 0.0, 1.5, 1.5, 0.0, 1.9, 1.2, 0.0, 0.0, 0.0, 0.0, 100.6, 150.0, 9.4, 63.8, 165.0, 37.3, 19.2, 119.5, 162.1, 202.5, 121.4, 134.8, 0.0, 6.6, 101.1, 144.9, 135.1, 119.1, 0.0, 1.1, 85.5, 148.3, 1.1, 0.0, 79.0, 100.9, 90.5, 35.2, 7.4, 45.9, 132.4, 110.4, 15.4, 119.1, 103.1, 130.8, 71.8, 30.7, 121.0, 134.9, 7.1, 171.7, 104.0, 18.2, 89.9, 166.2, 54.1, 36.9, 0.2, 37.5, 142.0, 0.0, 19.1, 144.6, 28.5, 3.3, 115.0, 53.5, 124.8, 131.3, 140.1, 47.1, 95.3, 100.9, 47.3, 117.5, 50.7, 63.2, 113.6, 139.8, 131.1, 13.3, 79.1, 141.6, 26.5, 31.0, 144.5, 41.0, 2.0, 120.7, 77.3, 8.3, 77.2, 117.2, 48.1, 86.2, 14.3, 19.6, 90.5, 101.4, 0.0, 4.3, 80.8, 98.9, 67.2, 1.3, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.5
};
static const double kHeaderMaxDistance = 12.0;
// Threshold 12.0 (coarse search -8..+32 px in 2 px steps, then +-1 px; every cell sampled bilinearly at
// 8x8 points in reference coordinates, so the value does not depend on the input size): every
// single-battle frame of the 49 recordings is within 8.9 at 1920x1080 (ranked at dx about 0, casual at
// dx +26), and the same frames scaled to 1600x900, 1280x720 and 960x540 stay within 8.5; other titles in
// the same frames ("ランクバトル", "カジュアルバトル", the empty area) are 17.8 or more. The double-battle
// title ("ダブルバトル", selection_header_double.inc) is about 37 from this template.
