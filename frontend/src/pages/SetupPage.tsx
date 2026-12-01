import * as React from "react";
import { useNavigate } from "react-router-dom";
import { TrendingUp, Loader2, AlertCircle, CheckCircle } from "lucide-react";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Label } from "@/components/ui/label";
import { apiFetch, storeToken } from "@/lib/apiClient";
import { useAuth } from "@/context/AuthContext";

export function SetupPage() {
  const navigate = useNavigate();
  const { isAuthenticated } = useAuth();

  const [username, setUsername] = React.useState("");
  const [email, setEmail] = React.useState("");
  const [password, setPassword] = React.useState("");
  const [confirmPassword, setConfirmPassword] = React.useState("");
  const [initialCapital, setInitialCapital] = React.useState("100000");

  const [isLoading, setIsLoading] = React.useState(false);
  const [formError, setFormError] = React.useState<string | null>(null);
  const [successMessage, setSuccessMessage] = React.useState<string | null>(null);
  const [isSetupComplete, setIsSetupComplete] = React.useState<boolean | null>(null);

  React.useEffect(() => {
    if (isAuthenticated) {
      navigate("/dashboard", { replace: true });
      return;
    }

    // Check setup status
    apiFetch<{ setup_complete: boolean }>("/api/v1/auth/setup-status")
      .then((data) => {
        setIsSetupComplete(data.setup_complete);
      })
      .catch(() => {
        setIsSetupComplete(false);
      });
  }, [isAuthenticated, navigate]);

  async function handleSubmit(e: React.FormEvent) {
    e.preventDefault();
    setFormError(null);

    if (!username.trim()) {
      setFormError("Username is required.");
      return;
    }
    if (password.length < 8) {
      setFormError("Password must be at least 8 characters long.");
      return;
    }
    if (password !== confirmPassword) {
      setFormError("Passwords do not match.");
      return;
    }
    const capital = parseFloat(initialCapital);
    if (isNaN(capital) || capital <= 0) {
      setFormError("Initial capital must be a positive number.");
      return;
    }

    setIsLoading(true);
    try {
      const res = await apiFetch<{
        status: string;
        token: string;
        user: { id: number; username: string; email?: string };
      }>("/api/v1/auth/setup", {
        method: "POST",
        body: JSON.stringify({
          username: username.trim(),
          email: email.trim(),
          password,
          initial_capital_inr: capital,
        }),
      });

      storeToken(res.token);
      const sessionUser = {
        id: String(res.user?.id ?? 1),
        username: res.user?.username ?? username.trim(),
        displayName: res.user?.username ?? username.trim(),
        accountCreatedAt: new Date().toISOString(),
      };
      sessionStorage.setItem("marketsim.session", JSON.stringify(sessionUser));

      setSuccessMessage("Account created successfully! Redirecting...");
      setTimeout(() => {
        window.location.href = "/dashboard";
      }, 1000);
    } catch (err) {
      setFormError(err instanceof Error ? err.message : "Account setup failed.");
    } finally {
      setIsLoading(false);
    }
  }

  if (isSetupComplete === true) {
    return (
      <div className="flex min-h-screen bg-background">
        <div className="flex w-full flex-1 items-center justify-center p-6">
          <div className="w-full max-w-md rounded-lg border border-border bg-card p-8 shadow-sm">
            <div className="mb-6 flex items-center gap-2.5">
              <div className="flex h-9 w-9 items-center justify-center rounded-md bg-primary text-white">
                <TrendingUp className="h-5 w-5" />
              </div>
              <span className="text-xl font-bold text-ink">MarketSim</span>
            </div>

            <h2 className="text-2xl font-bold text-ink">Account Already Registered</h2>
            <p className="mt-2 text-sm leading-relaxed text-ink-muted">
              An administrator account is already configured for this MarketSim terminal instance. Each local terminal environment supports a single dedicated trading account.
            </p>

            <div className="mt-6 space-y-3">
              <Button
                type="button"
                className="w-full"
                size="lg"
                onClick={() => navigate("/login")}
              >
                Return to Sign In
              </Button>
            </div>
          </div>
        </div>
      </div>
    );
  }

  return (
    <div className="flex min-h-screen bg-background">
      <div className="flex w-full flex-1 items-center justify-center p-6">
        <div className="w-full max-w-md">
          <div className="mb-8 flex items-center gap-2">
            <div className="flex h-9 w-9 items-center justify-center rounded-md bg-primary text-white">
              <TrendingUp className="h-5 w-5" />
            </div>
            <span className="text-xl font-bold text-ink">MarketSim First-Time Setup</span>
          </div>

          <h2 className="text-2xl font-bold text-ink">Create Administrator Account</h2>
          <p className="mt-1 text-sm text-ink-muted">
            Configure your local single-user paper-trading environment and virtual starting capital.
          </p>

          <form className="mt-6 space-y-4" onSubmit={handleSubmit}>
            {formError && (
              <div role="alert" className="flex items-start gap-2.5 rounded-md border border-negative/30 bg-negative-bg px-3.5 py-3 text-sm text-negative">
                <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
                <span>{formError}</span>
              </div>
            )}
            {successMessage && (
              <div role="alert" className="flex items-start gap-2.5 rounded-md border border-positive/30 bg-positive-bg px-3.5 py-3 text-sm text-positive">
                <CheckCircle className="mt-0.5 h-4 w-4 shrink-0" />
                <span>{successMessage}</span>
              </div>
            )}

            <div className="space-y-1">
              <Label htmlFor="username">Username</Label>
              <Input
                id="username"
                value={username}
                onChange={(e) => setUsername(e.target.value)}
                placeholder="Choose a username"
                required
              />
            </div>

            <div className="space-y-1">
              <Label htmlFor="email">Email (Optional)</Label>
              <Input
                id="email"
                type="email"
                value={email}
                onChange={(e) => setEmail(e.target.value)}
                placeholder="you@example.com"
              />
            </div>

            <div className="space-y-1">
              <Label htmlFor="capital">Initial Virtual Capital (₹ INR)</Label>
              <Input
                id="capital"
                type="number"
                value={initialCapital}
                onChange={(e) => setInitialCapital(e.target.value)}
                min="1000"
                step="1000"
                required
              />
            </div>

            <div className="space-y-1">
              <Label htmlFor="password">Password (min 8 characters)</Label>
              <Input
                id="password"
                type="password"
                value={password}
                onChange={(e) => setPassword(e.target.value)}
                required
              />
            </div>

            <div className="space-y-1">
              <Label htmlFor="confirmPassword">Confirm Password</Label>
              <Input
                id="confirmPassword"
                type="password"
                value={confirmPassword}
                onChange={(e) => setConfirmPassword(e.target.value)}
                required
              />
            </div>

            <Button type="submit" className="w-full mt-4" size="lg" disabled={isLoading}>
              {isLoading && <Loader2 className="h-4 w-4 animate-spin mr-2" />}
              {isLoading ? "Setting up..." : "Complete Setup & Launch"}
            </Button>

            <p className="mt-4 text-center text-xs text-ink-muted">
              Already have an account?{" "}
              <button
                type="button"
                onClick={() => navigate("/login")}
                className="font-semibold text-primary hover:underline"
              >
                Sign in
              </button>
            </p>
          </form>
        </div>
      </div>
    </div>
  );
}
