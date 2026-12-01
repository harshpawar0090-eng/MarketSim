import * as React from "react";
import { useNavigate, useLocation } from "react-router-dom";
import { TrendingUp, Eye, EyeOff, Loader2, AlertCircle } from "lucide-react";
import { useAuth } from "@/context/AuthContext";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Label } from "@/components/ui/label";
import { apiFetch } from "@/lib/apiClient";

export function LoginPage() {
  const { login, isLoading, isAuthenticated } = useAuth();
  const navigate = useNavigate();
  const location = useLocation();

  const [username, setUsername] = React.useState("");
  const [password, setPassword] = React.useState("");
  const [showPassword, setShowPassword] = React.useState(false);
  const [fieldErrors, setFieldErrors] = React.useState<{ username?: string; password?: string }>({});
  const [formError, setFormError] = React.useState<string | null>(null);

  React.useEffect(() => {
    if (isAuthenticated) {
      const dest = (location.state as { from?: string } | null)?.from ?? "/dashboard";
      navigate(dest, { replace: true });
      return;
    }
    // Auto-redirect to /setup if first launch
    apiFetch<{ setup_complete: boolean }>('/api/v1/auth/setup-status').then((data) => {
      if (!data.setup_complete) navigate('/setup', { replace: true });
    }).catch(() => {});
  }, [isAuthenticated, navigate, location.state]);

  function validate(): boolean {
    const errors: typeof fieldErrors = {};
    if (!username.trim()) errors.username = "Username is required.";
    if (!password) errors.password = "Password is required.";
    else if (password.length < 4) errors.password = "Password must be at least 4 characters.";
    setFieldErrors(errors);
    return Object.keys(errors).length === 0;
  }

  async function handleSubmit(e: React.FormEvent) {
    e.preventDefault();
    setFormError(null);
    if (!validate()) return;
    try {
      await login({ username, password });
    } catch (err) {
      setFormError(err instanceof Error ? err.message : "Unable to sign in. Please try again.");
    }
  }

  return (
    <div className="flex min-h-screen bg-background">
      {/* Brand panel */}
      <div className="relative hidden w-1/2 flex-col justify-between overflow-hidden bg-primary p-12 text-white lg:flex">
        <div className="absolute inset-0 opacity-[0.07]" style={{
          backgroundImage: "radial-gradient(circle at 1px 1px, white 1px, transparent 0)",
          backgroundSize: "28px 28px",
        }} />
        <div className="relative flex items-center gap-2.5">
          <div className="flex h-9 w-9 items-center justify-center rounded-md bg-white/15">
            <TrendingUp className="h-5 w-5" />
          </div>
          <span className="text-lg font-bold tracking-tight">MarketSim</span>
        </div>

        <div className="relative max-w-md">
          <h1 className="text-3xl font-bold leading-tight">
            A premium paper-trading terminal for the Indian markets.
          </h1>
          <p className="mt-4 text-sm leading-relaxed text-white/75">
            Practice trading NSE-listed instruments with realistic order execution,
            portfolio analytics, scenario testing and strategy backtesting — without
            risking real capital.
          </p>
          <ul className="mt-8 space-y-3 text-sm text-white/85">
            <li className="flex items-center gap-2.5">
              <span className="h-1.5 w-1.5 rounded-full bg-accent" /> Simulated order execution, real market structure
            </li>
            <li className="flex items-center gap-2.5">
              <span className="h-1.5 w-1.5 rounded-full bg-accent" /> Portfolio analytics & What-If scenario sandbox
            </li>
            <li className="flex items-center gap-2.5">
              <span className="h-1.5 w-1.5 rounded-full bg-accent" /> Strategy backtesting on historical data
            </li>
          </ul>
        </div>

        <p className="relative text-xs text-white/50">
          Educational paper-trading simulator. Not connected to real exchanges or brokers.
        </p>
      </div>

      {/* Form panel */}
      <div className="flex w-full flex-1 items-center justify-center p-6 lg:w-1/2">
        <div className="w-full max-w-sm">
          <div className="mb-8 flex items-center gap-2 lg:hidden">
            <div className="flex h-8 w-8 items-center justify-center rounded-md bg-primary text-white">
              <TrendingUp className="h-4.5 w-4.5" />
            </div>
            <span className="text-base font-bold text-ink">MarketSim</span>
          </div>

          <h2 className="text-xl font-bold text-ink">Sign in to your account</h2>
          <p className="mt-1.5 text-sm text-ink-muted">
            Enter your MarketSim credentials to access your paper-trading portfolio.
          </p>

          <form className="mt-7 space-y-5" onSubmit={handleSubmit} noValidate>
            {formError && (
              <div role="alert" className="flex items-start gap-2.5 rounded-md border border-negative/30 bg-negative-bg px-3.5 py-3 text-sm text-negative">
                <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
                <span>{formError}</span>
              </div>
            )}

            <div className="space-y-1.5">
              <Label htmlFor="username">Username</Label>
              <Input
                id="username"
                autoComplete="username"
                placeholder="Enter your username"
                value={username}
                onChange={(e) => setUsername(e.target.value)}
                error={!!fieldErrors.username}
                aria-invalid={!!fieldErrors.username}
                aria-describedby={fieldErrors.username ? "username-error" : undefined}
              />
              {fieldErrors.username && (
                <p id="username-error" className="text-xs font-medium text-negative">{fieldErrors.username}</p>
              )}
            </div>

            <div className="space-y-1.5">
              <div className="flex items-center justify-between">
                <Label htmlFor="password">Password</Label>
                <button type="button" className="text-xs font-medium text-primary hover:underline">
                  Forgot password?
                </button>
              </div>
              <div className="relative">
                <Input
                  id="password"
                  type={showPassword ? "text" : "password"}
                  autoComplete="current-password"
                  placeholder="Enter your password"
                  value={password}
                  onChange={(e) => setPassword(e.target.value)}
                  error={!!fieldErrors.password}
                  aria-invalid={!!fieldErrors.password}
                  aria-describedby={fieldErrors.password ? "password-error" : undefined}
                  className="pr-10"
                />
                <button
                  type="button"
                  onClick={() => setShowPassword((s) => !s)}
                  className="absolute right-3 top-1/2 -translate-y-1/2 text-ink-faint hover:text-ink-muted"
                  aria-label={showPassword ? "Hide password" : "Show password"}
                >
                  {showPassword ? <EyeOff className="h-4 w-4" /> : <Eye className="h-4 w-4" />}
                </button>
              </div>
              {fieldErrors.password && (
                <p id="password-error" className="text-xs font-medium text-negative">{fieldErrors.password}</p>
              )}
            </div>

            <Button type="submit" className="w-full" size="lg" disabled={isLoading}>
              {isLoading && <Loader2 className="h-4 w-4 animate-spin mr-2" />}
              {isLoading ? "Signing in..." : "Sign in"}
            </Button>

            <div className="relative my-4">
              <div className="absolute inset-0 flex items-center">
                <div className="w-full border-t border-border" />
              </div>
              <div className="relative flex justify-center text-xs uppercase">
                <span className="bg-background px-2 text-ink-muted">Or</span>
              </div>
            </div>

            <Button
              type="button"
              variant="outline"
              className="w-full"
              size="lg"
              onClick={() => navigate("/setup")}
            >
              Create Account
            </Button>

            <p className="text-center text-xs text-ink-muted">
              New to MarketSim?{" "}
              <button
                type="button"
                onClick={() => navigate("/setup")}
                className="font-semibold text-primary hover:underline"
              >
                Create an account
              </button>
            </p>
          </form>

          <p className="mt-6 text-center text-xs text-ink-faint">
            MarketSim is an educational simulator. No real money or live exchange connectivity is involved.
          </p>
        </div>
      </div>
    </div>
  );
}
