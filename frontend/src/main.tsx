import React from "react";
import ReactDOM from "react-dom/client";
import { BrowserRouter } from "react-router-dom";
import App from "./App";
import { AuthProvider } from "./context/AuthContext";
import { WatchlistProvider } from "./context/WatchlistContext";
import { TradingProvider } from "./context/TradingContext";
import { PreferencesProvider } from "./context/PreferencesContext";
import "./index.css";

ReactDOM.createRoot(document.getElementById("root")!).render(
  <React.StrictMode>
    <BrowserRouter>
      <AuthProvider>
        <TradingProvider>
          <WatchlistProvider>
            <PreferencesProvider>
              <App />
            </PreferencesProvider>
          </WatchlistProvider>
        </TradingProvider>
      </AuthProvider>
    </BrowserRouter>
  </React.StrictMode>
);
