// 兩片大的面疊在同一個平面：哪一片在前面看運氣。影片裡是兩種顏色混在一起的雜點，瀏覽器裡是一條一條、像梳子的花紋，鏡頭一動還會閃。
// 只說看得到的（鏡頭經過的地方、走得到的地方看得到），而且兩片的樣子不一樣；塞在牆裡、壓在地上的不算。check 和打包時都會說
#pragma once
#include "../scene/film.h"

namespace i2m {
struct Flush { std::string a, b; Vec3 at; f32 area = 0, wide = 0; };          // 哪兩樣東西（place 的 id，沒寫就是模型的名字）、疊著的地方、疊了幾平方公尺、最窄的那邊幾公尺
std::vector<Flush> flushFaces(Film& F);                                       // 會呼叫 F.camera。大的排前面
std::vector<std::string> flushSay(const std::vector<Flush>& v);               // 一句一處，寫給做場景的人看
}  // namespace i2m
