import { defineConfig } from "vite";

const engine = "http://127.0.0.1:8080";
export default defineConfig({
  server: {
    fs: { allow: [".."] },
    proxy: {
      "/api": {
        target: engine,
        changeOrigin: true,
        headers: { Origin: engine },
      },
    },
  },
});
