為了提前驗證概念，做出 execute indirect 實現的 pipeline DAG
1. 每個圓點都是一個 compute shader
2. 每個方點代表一個 buffer
3. 當一個 compute shader 以某個 buffer 為 input，就建一條 buffer --> compute shader 的邊
4. 當一個 compute shader output 到一個 buffer，就建一條 compute shader --> buffer 的邊
