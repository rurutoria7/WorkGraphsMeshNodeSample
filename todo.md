frustum dependent chunk terrain generating 跟原始的實現似乎不同，畫面上邊緣會缺塊（過度剔除）
重點不是有 artifact，重點是實現有沒有不一樣，需要修正的。

還有蘑菇現在在地上非常密集，跟原始實現也不同，這是為甚麽？

1. 原本的 Terrain LOD 實現的方式，似乎跟我們現在打算做的不一樣
原本的會根據精度，在同樣的面積 dispatch 多個不同的 mesh node
新的不曉得是怎麼實現的。請你善用 git 查看的指令來觀察

2. 調查 buffer 應該要開的大小

3. 