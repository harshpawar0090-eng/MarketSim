import { LogOut, RotateCcw } from "lucide-react";
import { useNavigate } from "react-router-dom";
import { useAuth } from "@/context/AuthContext";
import { usePreferences } from "@/context/PreferencesContext";
import { useAsync } from "@/hooks/useAsync";
import { MarketApi } from "@/services/api";
import { useToast } from "@/components/ui/toast";
import { Tabs, TabsList, TabsTrigger, TabsContent } from "@/components/ui/tabs";
import { Button } from "@/components/ui/button";
import { ProfileSection } from "@/components/settings/ProfileSection";
import { TradingPreferencesSection } from "@/components/settings/TradingPreferencesSection";
import { MarketDataPreferencesSection } from "@/components/settings/MarketDataPreferencesSection";
import { ApplicationPreferencesSection } from "@/components/settings/ApplicationPreferencesSection";

export function SettingsPage() {
  const { user, logout } = useAuth();
  const { preferences, updateTrading, updateMarketData, updateApplication, resetToDefaults } = usePreferences();
  const dataMode = useAsync(() => MarketApi.getDataMode(), []);
  const { push } = useToast();
  const navigate = useNavigate();

  async function handleLogout() {
    await logout();
    navigate("/login", { replace: true });
  }

  function handleReset() {
    resetToDefaults();
    push({ title: "Preferences reset", description: "Local settings were restored to their defaults.", tone: "info" });
  }

  return (
    <div className="space-y-6">
      <div className="flex items-center justify-between">
        <div>
          <h1 className="text-xl font-bold text-ink">Settings</h1>
          <p className="text-sm text-ink-muted">Account, trading, market-data and application preferences.</p>
        </div>
        <Button variant="outline" size="sm" onClick={handleReset}>
          <RotateCcw className="h-3.5 w-3.5" /> Reset local preferences
        </Button>
      </div>

      <Tabs defaultValue="profile">
        <TabsList>
          <TabsTrigger value="profile">Profile</TabsTrigger>
          <TabsTrigger value="trading">Trading</TabsTrigger>
          <TabsTrigger value="market-data">Market Data</TabsTrigger>
          <TabsTrigger value="application">Application</TabsTrigger>
        </TabsList>

        <TabsContent value="profile" className="space-y-5">
          <ProfileSection user={user} />
          <div className="flex justify-end">
            <Button variant="outline" onClick={handleLogout}>
              <LogOut className="h-4 w-4" /> Sign out
            </Button>
          </div>
        </TabsContent>

        <TabsContent value="trading">
          <TradingPreferencesSection preferences={preferences.trading} onChange={updateTrading} />
        </TabsContent>

        <TabsContent value="market-data">
          <MarketDataPreferencesSection
            preferences={preferences.marketData}
            currentDataMode={dataMode.data ?? null}
            onChange={updateMarketData}
          />
        </TabsContent>

        <TabsContent value="application">
          <ApplicationPreferencesSection preferences={preferences.application} onChange={updateApplication} />
        </TabsContent>
      </Tabs>
    </div>
  );
}
