import {
  LayoutDashboard, LineChart, Star, ArrowLeftRight, Briefcase,
  ListOrdered, PieChart, FlaskConical, History, Settings,
} from "lucide-react";
import type { LucideIcon } from "lucide-react";

export interface NavItem {
  label: string;
  path: string;
  icon: LucideIcon;
  comingSoon?: boolean;
}

export const NAV_ITEMS: NavItem[] = [
  { label: "Dashboard", path: "/dashboard", icon: LayoutDashboard },
  { label: "Markets", path: "/markets", icon: LineChart },
  { label: "Watchlists", path: "/watchlists", icon: Star },
  { label: "Trade", path: "/trade", icon: ArrowLeftRight },
  { label: "Portfolio", path: "/portfolio", icon: Briefcase },
  { label: "Orders", path: "/orders", icon: ListOrdered },
  { label: "Analytics", path: "/analytics", icon: PieChart },
  { label: "Scenario Lab", path: "/scenario-lab", icon: FlaskConical },
  { label: "Backtesting", path: "/backtesting", icon: History },
  { label: "Settings", path: "/settings", icon: Settings },
];
