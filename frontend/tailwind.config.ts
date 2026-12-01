import type { Config } from "tailwindcss";
import animate from "tailwindcss-animate";

export default {
  darkMode: ["class"],
  content: ["./index.html", "./src/**/*.{ts,tsx}"],
  theme: {
    container: {
      center: true,
      padding: "1.5rem",
      screens: { "2xl": "1400px" },
    },
    extend: {
      colors: {
        background: "#F7F8FC",
        surface: "#FFFFFF",
        border: "#E4E6F0",
        primary: {
          DEFAULT: "#373080",
          hover: "#2C2766",
          foreground: "#FFFFFF",
        },
        secondary: {
          DEFAULT: "#6257A6",
          foreground: "#FFFFFF",
        },
        accent: {
          DEFAULT: "#F2B632",
          foreground: "#2A2340",
        },
        positive: {
          DEFAULT: "#16864B",
          bg: "#E8F6EE",
        },
        negative: {
          DEFAULT: "#D64545",
          bg: "#FCEAEA",
        },
        ink: {
          DEFAULT: "#1B1A33",
          muted: "#6B6B85",
          faint: "#9494A8",
        },
      },
      fontFamily: {
        sans: [
          "Inter",
          "-apple-system",
          "BlinkMacSystemFont",
          "Segoe UI",
          "sans-serif",
        ],
        mono: ["IBM Plex Mono", "ui-monospace", "monospace"],
      },
      borderRadius: {
        sm: "6px",
        md: "8px",
        lg: "10px",
        xl: "14px",
      },
      boxShadow: {
        card: "0 1px 2px rgba(27, 26, 51, 0.04), 0 1px 8px rgba(27, 26, 51, 0.04)",
        popover: "0 4px 24px rgba(27, 26, 51, 0.12)",
      },
      keyframes: {
        "fade-in": { from: { opacity: "0" }, to: { opacity: "1" } },
        "slide-up": {
          from: { opacity: "0", transform: "translateY(4px)" },
          to: { opacity: "1", transform: "translateY(0)" },
        },
      },
      animation: {
        "fade-in": "fade-in 0.15s ease-out",
        "slide-up": "slide-up 0.2s ease-out",
      },
    },
  },
  plugins: [animate],
} satisfies Config;
