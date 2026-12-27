// 從嘴縫看進去：打包時看不到的口腔內側拿掉了，視線會一路穿到後腦勺的背面。那裡不畫的話就直接看到天空，嘴角會有一兩個白點
// 視線從嘴巴正中三公分以內經過、打到的東西在嘴巴後面，就是這種。先畫深度的和上色的兩支程式都用這一個
uniform vec4 uMouth;                                                          // 嘴巴在哪、張開幾成（沒有嘴的：2）
bool throat(vec3 P) { vec3 d = normalize(P - uCam.xyz), m = uMouth.xyz - uCam.xyz; float t = dot(m, d); return uMouth.w < 1.5 && length(m - d * t) < 0.032 && dot(P - uCam.xyz, d) > t; }
