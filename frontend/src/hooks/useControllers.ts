import { useCallback, useMemo, useState } from 'react';
import {
  loadActiveControllerId,
  loadControllers,
  saveActiveControllerId,
  saveControllers,
  type ControllerProfile,
} from '../controllers/storage';

export function useControllers() {
  const [controllers, setControllers] = useState<ControllerProfile[]>(() => loadControllers());
  const [activeId, setActiveId] = useState<string | null>(() => {
    const stored = loadActiveControllerId();
    if (stored) return stored;
    // First run after migrating a legacy single-device credential, or just the first controller ever
    // added: default to the only one on record rather than leaving the dashboard on an empty state.
    const initial = loadControllers();
    return initial.length === 1 ? initial[0].id : null;
  });

  const addController = useCallback((profile: Omit<ControllerProfile, 'id'>) => {
    const created: ControllerProfile = { ...profile, id: crypto.randomUUID() };
    setControllers((current) => {
      const next = [...current, created];
      saveControllers(next);
      return next;
    });
    setActiveId(created.id);
    saveActiveControllerId(created.id);
    return created;
  }, []);

  const removeController = useCallback(
    (id: string) => {
      setControllers((current) => {
        const next = current.filter((c) => c.id !== id);
        saveControllers(next);
        return next;
      });
      setActiveId((current) => {
        if (current !== id) return current;
        const next = null;
        saveActiveControllerId(next);
        return next;
      });
    },
    [],
  );

  const renameController = useCallback((id: string, label: string) => {
    setControllers((current) => {
      const next = current.map((c) => (c.id === id ? { ...c, label } : c));
      saveControllers(next);
      return next;
    });
  }, []);

  const updateController = useCallback((id: string, patch: Omit<ControllerProfile, 'id'>) => {
    setControllers((current) => {
      const next = current.map((c) => (c.id === id ? { ...patch, id } : c));
      saveControllers(next);
      return next;
    });
  }, []);

  const setActive = useCallback((id: string | null) => {
    setActiveId(id);
    saveActiveControllerId(id);
  }, []);

  const activeController = useMemo(
    () => controllers.find((c) => c.id === activeId) ?? null,
    [controllers, activeId],
  );

  return {
    controllers,
    activeId,
    activeController,
    addController,
    removeController,
    renameController,
    updateController,
    setActive,
  };
}
