import * as React from "react";

interface AsyncState<T> {
  data: T | null;
  isLoading: boolean;
  error: string | null;
}

// Small helper so pages get consistent loading/error/empty states (informative feedback,
// one of Shneiderman's golden rules) without repeating boilerplate.
export function useAsync<T>(fn: () => Promise<T>, deps: React.DependencyList = []): AsyncState<T> & { reload: () => void } {
  const [state, setState] = React.useState<AsyncState<T>>({ data: null, isLoading: true, error: null });
  const [tick, setTick] = React.useState(0);

  React.useEffect(() => {
    let cancelled = false;
    // Keep previously loaded data visible while a dependent value refreshes (for example,
    // during the synthetic market tick). Only show the initial skeleton when no data exists.
    setState((s) => ({ ...s, isLoading: s.data === null, error: null }));
    fn()
      .then((data) => {
        if (!cancelled) setState({ data, isLoading: false, error: null });
      })
      .catch((err) => {
        if (!cancelled) setState((previous) => ({
          data: previous.data,
          isLoading: false,
          error: err instanceof Error ? err.message : "Something went wrong.",
        }));
      });
    return () => {
      cancelled = true;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [...deps, tick]);

  return { ...state, reload: () => setTick((t) => t + 1) };
}
