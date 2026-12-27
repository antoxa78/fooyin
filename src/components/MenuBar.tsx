import { useState, useRef, useEffect } from "react";

interface MenuItem {
  label: string;
  shortcut?: string;
  onClick: () => void;
  divider?: boolean;
  checked?: boolean;
  submenu?: MenuItem[];
}

interface MenuBarProps {
  onOpenFiles: (files: File[]) => void;
  onOpenFolder: (files: File[]) => void;
  showLibraryTree: boolean;
  onToggleLibraryTree: () => void;
  onShowAbout: () => void;
}

export default function MenuBar({
  onOpenFiles,
  onOpenFolder,
  showLibraryTree,
  onToggleLibraryTree,
}: MenuBarProps) {
  const [openMenu, setOpenMenu] = useState<string | null>(null);
  const menuBarRef = useRef<HTMLDivElement>(null);
  const fileInputRef = useRef<HTMLInputElement>(null);
  const folderInputRef = useRef<HTMLInputElement>(null);

  // Close menu when clicking outside
  useEffect(() => {
    const handleClickOutside = (e: MouseEvent) => {
      if (menuBarRef.current && !menuBarRef.current.contains(e.target as Node)) {
        setOpenMenu(null);
      }
    };
    document.addEventListener("mousedown", handleClickOutside);
    return () => document.removeEventListener("mousedown", handleClickOutside);
  }, []);

  // Keyboard shortcut handler
  useEffect(() => {
    const handleKeyDown = (e: KeyboardEvent) => {
      if ((e.ctrlKey || e.metaKey) && e.key === "o") {
        e.preventDefault();
        if (e.shiftKey) {
          handleOpenFolder();
        } else {
          handleOpenFiles();
        }
      }
      if ((e.ctrlKey || e.metaKey) && e.key === "l") {
        e.preventDefault();
        onToggleLibraryTree();
      }
    };
    document.addEventListener("keydown", handleKeyDown);
    return () => document.removeEventListener("keydown", handleKeyDown);
  }, [onToggleLibraryTree]);

  const handleOpenFiles = () => {
    setOpenMenu(null);
    fileInputRef.current?.click();
  };

  const handleOpenFolder = () => {
    setOpenMenu(null);
    folderInputRef.current?.click();
  };

  const handleFileInputChange = (e: React.ChangeEvent<HTMLInputElement>) => {
    const files = Array.from(e.target.files || []);
    if (files.length > 0) {
      onOpenFiles(files);
    }
    e.target.value = "";
  };

  const handleFolderInputChange = (e: React.ChangeEvent<HTMLInputElement>) => {
    const files = Array.from(e.target.files || []);
    if (files.length > 0) {
      onOpenFolder(files);
    }
    e.target.value = "";
  };

  const handleToggleLayout = (mode: string) => {
    setOpenMenu(null);
    if (mode === "without-library-tree") {
      if (showLibraryTree) {
        onToggleLibraryTree();
      }
    } else if (mode === "with-library-tree") {
      if (!showLibraryTree) {
        onToggleLibraryTree();
      }
    }
  };

  // File menu items
  const fileMenuItems: MenuItem[] = [
    {
      label: "Open Files...",
      shortcut: "Ctrl+O",
      onClick: handleOpenFiles,
    },
    {
      label: "Open Folder...",
      shortcut: "Ctrl+Shift+O",
      onClick: handleOpenFolder,
    },
    {
      label: "",
      onClick: () => {},
      divider: true,
    },
    {
      label: "Close",
      shortcut: "Ctrl+W",
      onClick: () => setOpenMenu(null),
    },
  ];

  // Layout menu items
  const layoutMenuItems: MenuItem[] = [
    {
      label: "Default Layout",
      checked: showLibraryTree,
      onClick: () => handleToggleLayout("with-library-tree"),
    },
    {
      label: "Without Library Tree",
      checked: !showLibraryTree,
      onClick: () => handleToggleLayout("without-library-tree"),
    },
    {
      label: "",
      onClick: () => {},
      divider: true,
    },
    {
      label: "Toggle Library Tree",
      shortcut: "Ctrl+L",
      onClick: () => {
        setOpenMenu(null);
        onToggleLibraryTree();
      },
    },
  ];

  const menus: { name: string; items: MenuItem[] }[] = [
    { name: "File", items: fileMenuItems },
    { name: "Layout", items: layoutMenuItems },
  ];

  return (
    <div ref={menuBarRef} className="relative">
      {/* Hidden file inputs */}
      <input
        ref={fileInputRef}
        type="file"
        multiple
        accept="audio/*,.mp3,.flac,.wav,.ogg,.m4a,.aac,.wma,.opus,.ape"
        className="hidden"
        onChange={handleFileInputChange}
      />
      <input
        ref={folderInputRef}
        type="file"
        multiple
        accept="audio/*,.mp3,.flac,.wav,.ogg,.m4a,.aac,.wma,.opus,.ape"
        className="hidden"
        {...({ webkitdirectory: "", directory: "", mozdirectory: "" } as React.InputHTMLAttributes<HTMLInputElement>)}
        onChange={handleFolderInputChange}
      />

      {/* Menu bar */}
      <div className="flex items-center gap-0.5 px-2 py-1 bg-gray-900/60 border-b border-gray-700/30">
        {menus.map((menu) => (
          <div key={menu.name} className="relative">
            <button
              onClick={() => setOpenMenu(openMenu === menu.name ? null : menu.name)}
              onMouseEnter={() => {
                if (openMenu) setOpenMenu(menu.name);
              }}
              className={`px-3 py-1 text-xs rounded transition-colors ${
                openMenu === menu.name
                  ? "bg-gray-700 text-white"
                  : "text-gray-400 hover:text-white hover:bg-gray-800"
              }`}
            >
              {menu.name}
            </button>

            {/* Dropdown */}
            {openMenu === menu.name && (
              <div className="absolute top-full left-0 mt-0.5 min-w-[220px] bg-gray-800 border border-gray-700 rounded-lg shadow-xl shadow-black/40 py-1 z-50">
                {menu.items.map((item, idx) =>
                  item.divider ? (
                    <div key={idx} className="my-1 h-px bg-gray-700/50 mx-2" />
                  ) : (
                    <button
                      key={idx}
                      onClick={item.onClick}
                      className="w-full flex items-center justify-between px-3 py-1.5 text-xs text-gray-300 hover:bg-green-600/20 hover:text-white transition-colors"
                    >
                      <span className="flex items-center gap-2">
                        {/* Checkmark for checked items */}
                        <span className="w-3 text-center">
                          {item.checked !== undefined && (
                            item.checked ? (
                              <svg width="10" height="10" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="3" strokeLinecap="round" strokeLinejoin="round" className="text-green-400">
                                <polyline points="20 6 9 17 4 12" />
                              </svg>
                            ) : null
                          )}
                        </span>
                        {item.label}
                      </span>
                      {item.shortcut && (
                        <span className="text-[10px] text-gray-500 ml-6">{item.shortcut}</span>
                      )}
                    </button>
                  )
                )}
              </div>
            )}
          </div>
        ))}
      </div>
    </div>
  );
}
