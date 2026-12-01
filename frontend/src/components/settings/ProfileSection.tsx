import { ShieldCheck } from "lucide-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import { Label } from "@/components/ui/label";
import { Input } from "@/components/ui/input";
import type { User } from "@/types";

export function ProfileSection({ user }: { user: User | null }) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Account & Profile</CardTitle>
        <Badge variant="neutral">Read-only</Badge>
      </CardHeader>
      <CardContent className="space-y-4">
        <div className="grid grid-cols-1 gap-4 sm:grid-cols-2">
          <div>
            <Label htmlFor="settings-username">Username</Label>
            <Input id="settings-username" value={user?.username ?? ""} disabled className="mt-1.5" />
          </div>
          <div>
            <Label htmlFor="settings-displayname">Display name</Label>
            <Input id="settings-displayname" value={user?.displayName ?? ""} disabled className="mt-1.5" />
          </div>
          <div>
            <Label htmlFor="settings-created">Account created</Label>
            <Input
              id="settings-created"
              value={user ? new Date(user.accountCreatedAt).toLocaleDateString("en-IN", { year: "numeric", month: "long", day: "numeric" }) : ""}
              disabled
              className="mt-1.5"
            />
          </div>
        </div>
        <p className="text-xs text-ink-faint">
          Editing your profile requires a backend account-management endpoint, which isn't available yet — this
          project currently provisions a single local user (per DECISIONS.md D-007). These fields are shown
          read-only rather than appearing to save changes that wouldn't persist anywhere.
        </p>
        <div className="flex items-start gap-2.5 rounded-md border border-border bg-ink/[0.02] px-3.5 py-3 text-xs text-ink-muted">
          <ShieldCheck className="mt-0.5 h-4 w-4 shrink-0 text-ink-faint" />
          <span>No API keys, tokens or credentials are stored in or displayed by this application.</span>
        </div>
      </CardContent>
    </Card>
  );
}
