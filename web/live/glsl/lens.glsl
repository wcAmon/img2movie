// 模糊圈的半徑（一半大小的像素；負：比對焦點近）。uLens：鏡頭光圈換成像素的係數、對焦距離、最大半徑、最多取幾點
uniform vec4 uLens;
float zOf(float d) { return 1.0 / (uInvVP[2][3] * (d * 2.0 - 1.0) + uInvVP[3][3]); }      // 深度圖 → 離鏡頭幾公尺。近、遠在哪裡直接問這一格的投影，不另外寫數字：以前寫死遠 160 公尺，遠平面改成一公里以後，對焦在三十公尺外的東西整片糊掉
float cocOf(float z) { return clamp(uLens.x * (z - uLens.y) / z, -uLens.z, uLens.z); }
