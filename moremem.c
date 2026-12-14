/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <grub/dl.h>
#include <grub/command.h>
#include <grub/efi/efi.h>
#include <grub/mm.h>
#include <grub/misc.h>
#include <grub/err.h>
#include <grub/elf.h>
GRUB_MOD_LICENSE ("GPLv3+");

#define PAGE 4096ULL
struct pocket { grub_uint64_t start, pages; unsigned id; };
#define LIMIT 4096
static struct pocket registry[LIMIT], scratch[LIMIT];
static unsigned count, used;
static grub_command_t commands[5];

/* Type for grub_mm_init_region */
typedef void (*grub_mm_init_region_func_t)(void *start, grub_size_t size);

/* Find a symbol in GRUB's ELF symbol table at runtime */
static void *find_symbol(const char *name)
{
  /* Walk ELF headers starting from GRUB's base */
  /* GRUB modules are loaded at known addresses; we find the core image */
  /* by examining the module's own loaded image */
  grub_dl_t mod = grub_dl_get("moremem");
  if (!mod)
    return 0;

  /* The module's image contains a reference to GRUB core */
  /* We need to find GRUB's ELF header - scan backwards from module */
  void *base = 0;
  /* Try to find ELF header by scanning memory */
  grub_uint64_t addr = (grub_uint64_t)(grub_uintptr_t)mod;
  /* Align down to page boundary and scan */
  addr &= ~(grub_uint64_t)0xFFF;
  for (grub_uint64_t i = 0; i < 0x1000000; i += 4096)
  {
    grub_uint64_t check = addr - i;
    if (check < 0x100000)
      break;
    /* Check for ELF magic */
    if (*(grub_uint32_t *)check == 0x464C457F) /* ELF magic */
    {
      base = (void *)check;
      break;
    }
  }
  if (!base)
    return 0;

  /* Parse ELF64 header */
  Elf64_Ehdr *ehdr = (Elf64_Ehdr *)base;
  if (ehdr->e_ident[0] != 0x7F || ehdr->e_ident[1] != 'E' ||
      ehdr->e_ident[2] != 'L' || ehdr->e_ident[3] != 'F')
    return 0;

  /* Find section header string table */
  Elf64_Shdr *shdr = (Elf64_Shdr *)((char *)base + ehdr->e_shoff);
  Elf64_Shdr *shstrtab = &shdr[ehdr->e_shstrndx];
  char *strtab = (char *)base + shstrtab->sh_offset;

  /* Find .symtab and .strtab sections */
  Elf64_Sym *symtab = 0;
  grub_uint64_t symtab_size = 0;
  char *symstrtab = 0;

  for (int i = 0; i < ehdr->e_shnum; i++)
  {
    if (shdr[i].sh_type == SHT_SYMTAB)
    {
      symtab = (Elf64_Sym *)((char *)base + shdr[i].sh_offset);
      symtab_size = shdr[i].sh_size;
    }
    if (shdr[i].sh_type == SHT_STRTAB && i != ehdr->e_shstrndx)
    {
      /* Check if this is the symbol string table */
      const char *section_name = strtab + shdr[i].sh_name;
      if (grub_strcmp(section_name, ".strtab") == 0)
        symstrtab = (char *)base + shdr[i].sh_offset;
    }
  }

  if (!symtab || !symstrtab)
    return 0;

  /* Search for the symbol */
  int num_syms = symtab_size / sizeof(Elf64_Sym);
  for (int i = 0; i < num_syms; i++)
  {
    const char *sym_name = symstrtab + symtab[i].st_name;
    if (grub_strcmp(sym_name, name) == 0)
    {
      return (void *)(grub_uintptr_t)symtab[i].st_value;
    }
  }

  return 0;
}

/* Resolve grub_mm_init_region at runtime */
static grub_mm_init_region_func_t resolve_mm_init_region(void)
{
  static grub_mm_init_region_func_t func = 0;
  if (func)
    return func;

  func = (grub_mm_init_region_func_t)find_symbol("grub_mm_init_region");
  return func;
}

static grub_err_t scan(void)
{
  grub_efi_uintn_t size = 0, stride = 0, key = 0;
  grub_efi_uint32_t version = 0;
  grub_efi_memory_descriptor_t *map = 0;
  unsigned i, j;
  int rc;
  used = 0;
  rc = grub_efi_get_memory_map(&size, map, &key, &stride, &version);
  if (rc < 0 || !size || !stride)
    return grub_error(GRUB_ERR_IO, "cannot size EFI memory map");
  for (i = 0; i < 8; i++)
  {
    if (size > ~(grub_efi_uintn_t)0 - 4096)
      return grub_error(GRUB_ERR_OUT_OF_RANGE, "memory map too large");
    size += 4096;
    map = grub_malloc(size);
    if (!map) return grub_errno;
    rc = grub_efi_get_memory_map(&size, map, &key, &stride, &version);
    if (rc == 1) break;
    grub_free(map); map = 0;
    if (rc < 0) break;
  }
  if (!map) return grub_error(GRUB_ERR_IO, "cannot read EFI memory map");
  if (stride < sizeof(*map) || size % stride)
  { grub_free(map); return grub_error(GRUB_ERR_IO, "invalid EFI map"); }
  for (grub_efi_uintn_t off = 0; off < size; off += stride)
  {
    grub_efi_memory_descriptor_t *d = (void *)((char *)map + off);
    if (d->type != GRUB_EFI_CONVENTIONAL_MEMORY || !d->num_pages) continue;
    if (d->physical_start % PAGE || d->num_pages > (~(grub_uint64_t)0 - d->physical_start) / PAGE)
    { grub_free(map); return grub_error(GRUB_ERR_OUT_OF_RANGE, "invalid memory range"); }
    if (used == LIMIT)
    { grub_free(map); return grub_error(GRUB_ERR_OUT_OF_RANGE, "too many pockets"); }
    scratch[used++] = (struct pocket){d->physical_start, d->num_pages, 0};
  }
  grub_free(map);
  for (i = 1; i < used; i++)
  { struct pocket p = scratch[i]; j = i; while (j && scratch[j - 1].start > p.start) { scratch[j] = scratch[j - 1]; j--; } scratch[j] = p; }
  j = 0;
  for (i = 0; i < used; i++)
  {
    if (j && scratch[j - 1].start + scratch[j - 1].pages * PAGE == scratch[i].start)
      scratch[j - 1].pages += scratch[i].pages;
    else scratch[j++] = scratch[i];
  }
  used = j;
  for (i = 1; i < used; i++)
  { struct pocket p = scratch[i]; j = i; while (j && scratch[j - 1].pages < p.pages) { scratch[j] = scratch[j - 1]; j--; } scratch[j] = p; }
  return GRUB_ERR_NONE;
}

static void refresh(void)
{
  unsigned i;
  count = used;
  for (i = 0; i < count; i++) { registry[i] = scratch[i]; registry[i].id = i + 1; }
}

static grub_err_t claim(struct pocket p)
{
  void *base;
  grub_mm_init_region_func_t init_region;
  if (!p.start || p.pages > (~(grub_size_t)0) / PAGE)
    return grub_error(GRUB_ERR_OUT_OF_RANGE, "unsupported pocket range");
  base = grub_efi_allocate_pages_real(p.start, p.pages, GRUB_EFI_ALLOCATE_ADDRESS, GRUB_EFI_LOADER_DATA);
  if (!base) return grub_error(GRUB_ERR_OUT_OF_MEMORY, "EFI rejected pocket allocation");

  /* Find and call grub_mm_init_region via ELF symbol table */
  init_region = resolve_mm_init_region();
  if (init_region)
    init_region(base, (grub_size_t)(p.pages * PAGE));
  else
    grub_printf("Warning: could not resolve grub_mm_init_region\n");

  return GRUB_ERR_NONE;
}

static grub_err_t avail(grub_command_t cmd __attribute__((unused)), int argc, char **argv __attribute__((unused)))
{
  grub_uint64_t total = 0; unsigned i;
  if (argc) return grub_error(GRUB_ERR_BAD_ARGUMENT, "usage: avail");
  if (scan()) return grub_errno;
  for (i = 0; i < used; i++) total += scratch[i].pages * PAGE;
  grub_printf("Available firmware memory: %llu bytes\n", (unsigned long long)total);
  return GRUB_ERR_NONE;
}

static grub_err_t pockets(grub_command_t cmd __attribute__((unused)), int argc, char **argv __attribute__((unused)))
{
  if (argc) return grub_error(GRUB_ERR_BAD_ARGUMENT, "usage: pockets");
  if (scan()) return grub_errno;
  refresh(); return GRUB_ERR_NONE;
}

static grub_err_t lspockets(grub_command_t cmd __attribute__((unused)), int argc, char **argv)
{
  unsigned chunk = 8, i;
  if (argc == 2 && !grub_strcmp(argv[0], "--chunksize"))
  { if (!grub_strcmp(argv[1], "4")) chunk = 4; else if (!grub_strcmp(argv[1], "16")) chunk = 16; else if (grub_strcmp(argv[1], "8")) goto bad; }
  else if (argc) goto bad;
  if (scan()) return grub_errno;
  refresh();
  grub_printf("ID CHUNKS START END\n");
  for (i = 0; i < count; i++)
    grub_printf("%u %llu 0x%llx 0x%llx\n", registry[i].id, (unsigned long long)(registry[i].pages * PAGE / chunk), (unsigned long long)registry[i].start, (unsigned long long)(registry[i].start + registry[i].pages * PAGE - 1));
  return GRUB_ERR_NONE;
bad: return grub_error(GRUB_ERR_BAD_ARGUMENT, "usage: lspockets [--chunksize 4|8|16]");
}

static grub_err_t allocpocket(grub_command_t cmd __attribute__((unused)), int argc, char **argv)
{
  unsigned long id; const char *end; unsigned i; struct pocket p;
  if (argc != 1) return grub_error(GRUB_ERR_BAD_ARGUMENT, "usage: allocpocket ID");
  id = grub_strtoul(argv[0], &end, 10);
  if (grub_errno) return grub_errno;
  if (*end || !id || id > count || !registry[id - 1].pages) return grub_error(GRUB_ERR_BAD_ARGUMENT, "unknown pocket ID");
  p = registry[id - 1];
  if (scan()) return grub_errno;
  for (i = 0; i < used; i++)
    if (scratch[i].start <= p.start && scratch[i].start + scratch[i].pages * PAGE >= p.start + p.pages * PAGE)
    { if (claim(p)) return grub_errno; registry[id - 1].pages = 0; return GRUB_ERR_NONE; }
  return grub_error(GRUB_ERR_BAD_ARGUMENT, "pocket no longer available; refresh registry");
}

static grub_err_t allocavail(grub_command_t cmd __attribute__((unused)), int argc, char **argv __attribute__((unused)))
{
  unsigned i;
  if (argc) return grub_error(GRUB_ERR_BAD_ARGUMENT, "usage: allocavail");
  if (scan()) return grub_errno;
  for (i = 0; i < used; i++)
  { if (claim(scratch[i])) return grub_errno; count = 0; }
  return GRUB_ERR_NONE;
}

GRUB_MOD_INIT(moremem)
{
  count = used = 0;
  commands[0] = grub_register_command("avail", avail, "", "Show available EFI memory");
  commands[1] = grub_register_command("allocavail", allocavail, "", "Add available EFI memory to GRUB heap");
  commands[2] = grub_register_command("lspockets", lspockets, "[--chunksize SIZE]", "List available memory pockets");
  commands[3] = grub_register_command("pockets", pockets, "", "Refresh pocket registry");
  commands[4] = grub_register_command("allocpocket", allocpocket, "ID", "Add selected pocket to GRUB heap");
}

GRUB_MOD_FINI(moremem)
{
  unsigned i; for (i = 0; i < 5; i++) if (commands[i]) grub_unregister_command(commands[i]);
}
