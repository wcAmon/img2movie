// 模糊圈的半徑（一半大小的像素；負：比對焦點近）。uLens：鏡頭光圈換成像素的係數、對焦距離、最大半徑、最多取幾點
uniform vec4 uLens;
float zOf(float d) { return 9.6 / (160.0 - d * 159.94); }                     // 深度圖 → 離鏡頭幾公尺（近 0.06、遠 160）
float cocOf(float z) { return clamp(uLens.x * (z - uLens.y) / z, -uLens.z, uLens.z); }
